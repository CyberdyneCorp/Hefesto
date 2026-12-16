// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Package path templates (capability tapeout-shuttle-packages "Package
// layout templates", "Package input limits"; design D9, D12; Q-TAPEOUT-24,
// -102, -107, -158).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"

#include <utility>

#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;

diag::Diagnostic placeholder_error(std::string_view text, std::string_view name, std::string_view why) {
  return diag::make(codes::kPlaceholder, "package path \"" + std::string{text} + "\": placeholder {" +
                                             std::string{name} + "} " + std::string{why});
}

/// The value of placeholder `name`, or nullptr when it has none.
const std::string* placeholder_value(std::string_view name, const Placeholders& values) {
  if (name == "top") {
    return &values.top;
  }
  if (name == "pdk") {
    return &values.pdk;
  }
  if (name == "slot") {
    return &values.slot;
  }
  const auto it = values.extra.find(name);
  return it == values.extra.end() ? nullptr : &it->second;
}

diag::Outcome<std::string> substitute(std::string_view text, std::string_view name, const Placeholders& values) {
  const std::string* value = placeholder_value(name, values);
  if (value == nullptr) {
    return placeholder_error(text, name, "is not defined for this profile");
  }
  if (value->empty()) {
    return placeholder_error(text, name, "has no value for this export");
  }
  if (value->find('/') != std::string::npos) {
    return diag::make(codes::kPathRule, "package path \"" + std::string{text} + "\": the value \"" + *value +
                                            "\" of {" + std::string{name} + "} holds '/' (Q-TAPEOUT-159)");
  }
  return *value;
}

std::string_view extension_of(Generator generator) {
  switch (generator) {
    case Generator::gds_gz:
      return ".gds.gz";
    case Generator::oas:
      return ".oas";
    default:
      return ".gds";
  }
}

/// `path` with its layout extension replaced by that of `to`.
std::string with_layout_extension(std::string path, Generator from, Generator to) {
  const std::string_view old_ext = extension_of(from);
  if (path.size() >= old_ext.size() && path.compare(path.size() - old_ext.size(), old_ext.size(), old_ext) == 0) {
    path.resize(path.size() - old_ext.size());
  }
  return path + std::string{extension_of(to)};
}

diag::Status apply_format(std::vector<PlannedFile>& files, const std::optional<std::string>& format) {
  if (!format) {
    return diag::Done{};
  }
  const auto generator = layout_generator(*format);
  if (!generator) {
    return diag::make(codes::kLayoutFormat, "layout format \"" + *format + "\" is not gds, gds.gz or oas");
  }
  bool applied = false;
  for (PlannedFile& file : files) {
    if (is_layout_generator(file.generator)) {
      file.path = with_layout_extension(std::move(file.path), file.generator, *generator);
      file.generator = *generator;
      applied = true;
    }
  }
  if (!applied) {
    return diag::make(codes::kLayoutFormat, "the profile has no layout entry for format \"" + *format + "\"");
  }
  return diag::Done{};
}

diag::Status check_expanded(const std::string& path) {
  if (auto checked = check_package_path(path); !checked) {
    return diag::make(codes::kPathRule, checked.error().text);
  }
  return diag::Done{};
}

diag::Status check_planned(const std::vector<PlannedFile>& files) {
  for (const PlannedFile& file : files) {
    if (auto checked = check_expanded(file.path); !checked) {
      return checked;
    }
    if (file.source) {
      if (auto checked = check_expanded(*file.source); !checked) {
        return checked;
      }
    }
  }
  return diag::Done{};
}

}  // namespace

std::optional<Generator> layout_generator(std::string_view format) noexcept {
  if (format == "gds") {
    return Generator::gds;
  }
  if (format == "gds.gz") {
    return Generator::gds_gz;
  }
  if (format == "oas") {
    return Generator::oas;
  }
  return std::nullopt;
}

bool is_layout_generator(Generator generator) noexcept {
  return generator == Generator::gds || generator == Generator::gds_gz || generator == Generator::oas;
}

diag::Outcome<std::string> expand_template(std::string_view text, const Placeholders& values) {
  std::string out;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t open = text.find('{', at);
    if (open == std::string_view::npos) {
      out.append(text.substr(at));
      break;
    }
    const std::size_t close = text.find('}', open);
    if (close == std::string_view::npos) {
      return placeholder_error(text, text.substr(open + 1), "is not closed");
    }
    out.append(text.substr(at, open - at));
    auto value = substitute(text, text.substr(open + 1, close - open - 1), values);
    if (!value) {
      return value.error();
    }
    out += value.value();
    at = close + 1;
  }
  return out;
}

diag::Outcome<std::vector<PlannedFile>> expand_paths(const ProgramProfile& profile, const Placeholders& values) {
  std::vector<PlannedFile> files;
  files.reserve(profile.package.size());
  for (const PackageEntry& entry : profile.package) {
    auto path = expand_template(entry.path, values);
    if (!path) {
      return path.error();
    }
    PlannedFile file{std::move(path).value(), entry.generator, entry.required, std::nullopt};
    if (entry.source) {
      auto source = expand_template(*entry.source, values);
      if (!source) {
        return source.error();
      }
      file.source = std::move(source).value();
    }
    files.push_back(std::move(file));
  }
  if (auto formatted = apply_format(files, values.layout_format); !formatted) {
    return formatted.error();
  }
  if (auto checked = check_planned(files); !checked) {
    return checked.error();
  }
  return files;
}

}  // namespace hefesto::tapeout::shuttle
