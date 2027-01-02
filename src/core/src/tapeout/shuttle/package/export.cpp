// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// export_package as a cancellable job (design D7-D10; Q-TAPEOUT-25, -26,
// -28, -30).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/export.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/package/validate/checks.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"
#include "tapeout/shuttle/package/export_files.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;
using detail::ExportPlan;
using detail::PackageFile;

void report_stage(const ExportRequest& request, std::string_view stage) {
  if (request.progress) {
    request.progress(stage);
  }
}

diag::Diagnostic cancelled(std::string_view where) {
  return diag::make(codes::kCancelled, "export cancelled " + std::string{where} +
                                           "; no MANIFEST.sha256 and no temporary file are left");
}

/// Assembles, then produces every file in memory; the scratch cell (if
/// any) is discarded before returning.
diag::Outcome<std::vector<PackageFile>> build_files(const ExportRequest& request, const ExportPlan& plan,
                                                     const std::vector<PlannedFile>& planned,
                                                     editor::EditorState& editor, ExportResult& result) {
  report_stage(request, kStageAssembly);
  AssemblyRequest assembly{request.profile, plan.top, plan.design, plan.slot, request.option, request.draft,
                           request.ports};
  auto assembled = assemble_top(assembly, editor);
  if (!assembled) {
    return assembled.error();
  }
  result.warnings.insert(result.warnings.end(), assembled.value().warnings.begin(), assembled.value().warnings.end());
  result.fill = assembled.value().fill;
  report_stage(request, kStageViews);
  auto files = detail::produce_files(request, plan, planned, assembled.value().assembled_top, editor, result.warnings);
  discard_assembly(assembled.value(), editor);
  return files;
}

diag::Status write_files(const ExportRequest& request, const std::vector<PackageFile>& files,
                         AtomicPackageWriter& writer) {
  for (const PackageFile& file : files) {
    if (request.cancel.requested()) {
      return cancelled("while writing");
    }
    auto done = file.keep ? writer.keep(file.path) : writer.write(file.path, file.bytes);
    if (!done) {
      return done.error();
    }
  }
  return diag::Done{};
}

/// Checks every path before the first write, so a symbolic link anywhere
/// stops the export with nothing written.
diag::Status check_paths(const std::vector<PackageFile>& files, const AtomicPackageWriter& writer) {
  for (const PackageFile& file : files) {
    if (auto checked = writer.check(file.path); !checked) {
      return checked;
    }
  }
  return writer.check(std::string{kManifestName});
}

void report_stale(const TargetInfo& target, const std::vector<PackageFile>& files, ExportResult& result) {
  for (const std::string& old : target.previous_files) {
    const bool listed = std::any_of(files.begin(), files.end(), [&old](const PackageFile& f) { return f.path == old; });
    if (!listed) {
      result.warnings.push_back(diag::make(codes::kStaleFile, "file " + old +
                                                                  " of the earlier export is not part of this "
                                                                  "export; it is kept"));
    }
  }
}

/// The checklist's run folder base (Q-TAPEOUT-331): `<project>/signoff`, or
/// `<folder>.signoff` beside the package folder; never inside the package.
std::filesystem::path signoff_base(const ExportRequest& request) {
  if (!request.project_dir.empty()) {
    return request.project_dir / "signoff";
  }
  std::filesystem::path folder = request.folder.lexically_normal();
  if (folder.filename().empty()) {
    folder = folder.parent_path();
  }
  return folder.parent_path() / (folder.filename().string() + ".signoff");
}

/// The SHA-256 the writer recorded for `path` (the manifest's), so the
/// layout is not hashed a second time; empty for a kept file.
std::string recorded_sha256(const AtomicPackageWriter& writer, const std::string& path) {
  const auto& written = writer.written();
  const auto found =
      std::find_if(written.begin(), written.end(), [&path](const WrittenFile& f) { return f.path == path; });
  return found == written.end() ? std::string{} : found->sha256;
}

SignoffSummary run_signoff(const ExportRequest& request, const std::vector<PackageFile>& files,
                           const AtomicPackageWriter& writer, const std::string& pdk, FillFreshness fill) {
  const auto layout = std::find_if(files.begin(), files.end(),
                                   [](const PackageFile& f) { return is_layout_generator(f.generator); });
  if (request.ports.signoff == nullptr || layout == files.end()) {
    return map_signoff(request.profile, not_run_summary(request.profile, kSignoffUnavailable), pdk);
  }
  SignoffRequest signoff{request.folder / layout->path, std::string{}, request.pdk_pin, request.profile,
                         signoff_base(request)};
  if (!layout->keep) {
    signoff.gds_sha256 = recorded_sha256(writer, layout->path);
    signoff.fill = fill;
  }
  auto ran = request.ports.signoff->run(signoff, request.cancel);
  if (!ran) {
    SignoffSummary failed = not_run_summary(request.profile, ran.error().text);
    failed.diagnostics.push_back(ran.error());
    return map_signoff(request.profile, failed, pdk);
  }
  return map_signoff(request.profile, ran.value(), pdk);
}

ValidateOptions validate_options(const ExportRequest& request, const ExportPlan& plan) {
  ValidateOptions o;
  o.top = plan.top;
  o.slot = plan.slot;
  o.option = request.option;
  o.extra = plan.placeholders.extra;
  o.layout_format = request.layout_format;
  return o;
}

/// Writes the package, validates it, runs sign-off and commits the
/// manifest and the archive.
diag::Status write_package(const ExportRequest& request, const ExportPlan& plan, const std::vector<PackageFile>& files,
                           ExportResult& result) {
  AtomicPackageWriter writer(request.folder, ManifestHeader{request.profile.id, request.profile.version});
  if (auto checked = check_paths(files, writer); !checked) {
    return checked;
  }
  report_stage(request, kStageWriting);
  if (auto written = write_files(request, files, writer); !written) {
    return written;
  }
  result.validation = validate_package(request.profile, request.folder, validate_options(request, plan)).messages;
  report_stage(request, kStageSignoff);
  result.signoff = run_signoff(request, files, writer, plan.placeholders.pdk, result.fill);
  if (request.cancel.requested()) {
    return cancelled("before the manifest");
  }
  auto manifest = writer.commit_manifest();
  if (!manifest) {
    return manifest.error();
  }
  result.manifest_sha256 = manifest.value();
  for (const WrittenFile& file : writer.written()) {
    result.files.push_back(file.path);
  }
  std::sort(result.files.begin(), result.files.end());
  return diag::Done{};
}

diag::Status write_archive(const ExportRequest& request, const ExportResult& result) {
  if (!request.zip) {
    return diag::Done{};
  }
  std::vector<std::string> entries = result.files;
  entries.emplace_back(kManifestName);
  return write_zip(request.folder, entries, *request.zip);
}

}  // namespace

std::string default_top(const ProgramProfile& profile) {
  if (profile.top.kind == TopRule::Kind::literal && !profile.top.literals.empty()) {
    return profile.top.literals.front();
  }
  return profile.top.default_name;
}

diag::Outcome<ExportResult> export_package(const ExportRequest& request, editor::EditorState& editor) {
  auto target = inspect_target_info(request.folder, request.profile);
  if (!target) {
    return target.error();
  }
  auto plan = detail::plan_export(request, editor);
  if (!plan) {
    return plan.error();
  }
  auto planned = expand_paths(request.profile, plan.value().placeholders);
  if (!planned) {
    return planned.error();
  }
  ExportResult result;
  result.folder = request.folder;
  result.top = plan.value().top;
  result.slot = plan.value().slot;
  result.target = target.value().kind;
  auto files = build_files(request, plan.value(), planned.value(), editor, result);
  if (!files) {
    return files.error();
  }
  report_stale(target.value(), files.value(), result);
  if (auto written = write_package(request, plan.value(), files.value(), result); !written) {
    return written.error();
  }
  report_stage(request, kStageArchive);
  if (auto archived = write_archive(request, result); !archived) {
    result.warnings.push_back(archived.error());
  }
  ValidationReport report{result.validation, result.top, {}};
  result.readiness = build_readiness(request.profile, report, result.signoff, request.draft, true).value();
  result.summary = summary_lines(request.profile, result.readiness, result.signoff, result.folder,
                                 result.manifest_sha256);
  return result;
}

}  // namespace hefesto::tapeout::shuttle
