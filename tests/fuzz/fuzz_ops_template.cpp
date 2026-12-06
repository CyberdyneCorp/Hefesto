// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for project templates (capability
// hefesto-onboarding-and-help "Template format and limits"; Q-TAPEOUT-148;
// openspec/changes/m13-operations design D20, task 18.1). Mode byte:
//   even  the rest is `template.json`: parsed with the default limits, then
//         every destination is expanded with sample values and planned
//         against an in-memory tree whose files are short.
//   odd   the rest is one path, checked by the path rules raw and after
//         placeholder substitution.
// Checks: no crash, no leak, no hang; deterministic results; an accepted
// template is within every limit, and every path it lists passes the rules.
// Seeds: every built-in template.json behind the mode byte `J`, and a few
// paths behind `Q` (corpus/fuzz_ops_template/).
//
// Owner: PROJECT.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <set>
#include <string_view>
#include <utility>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/ops/templates/instantiate.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/ops/templates/template.hpp"

namespace {

namespace templates = hefesto::ops::templates;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

/// Every listed source answers with a short text holding the placeholders.
class MemoryTree final : public templates::TemplateTree {
 public:
  explicit MemoryTree(std::string manifest) : manifest_(std::move(manifest)) {}

  [[nodiscard]] hefesto::diag::Outcome<std::uint64_t> size(std::string_view relative) const override {
    return static_cast<std::uint64_t>(text(relative).size());
  }
  [[nodiscard]] hefesto::diag::Outcome<std::string> read(std::string_view relative,
                                                         std::uint64_t max_bytes) const override {
    return text(relative).substr(0, static_cast<std::size_t>(max_bytes));
  }
  [[nodiscard]] std::string location() const override { return "fuzz"; }

 private:
  [[nodiscard]] std::string text(std::string_view relative) const {
    return relative == templates::kManifestName ? manifest_ : "{name} {pdk} {pdk_version} {x\n";
  }
  std::string manifest_;
};

void check_accepted(const templates::Template& tpl, const templates::TemplateLimits& limits) {
  require(tpl.files.size() <= limits.max_files);
  require(!tpl.id.empty() && !tpl.pdk_variants.empty());
  std::set<std::string> dests;
  for (const auto& file : tpl.files) {
    require(templates::check_relative_path(file.source, limits, "source", "fuzz").ok());
    require(templates::check_relative_path(file.dest, limits, "destination", "fuzz").ok());
    require(dests.insert(file.dest).second);
    require(file.dest != "hefesto.project");
  }
}

void fuzz_manifest(std::string_view text) {
  const templates::TemplateLimits limits;
  const auto first = templates::parse_template(text, limits, "fuzz");
  const auto second = templates::parse_template(text, limits, "fuzz");
  require(first.ok() == second.ok());
  if (!first.ok()) {
    require(first.error().code.starts_with("OPS-TEMPLATE-"));
    require(first.error() == second.error());
    return;
  }
  require(first.value() == second.value());
  check_accepted(first.value(), limits);
  auto loaded = templates::load_template(std::make_shared<MemoryTree>(std::string{text}), limits);
  if (!loaded.ok()) {
    require(loaded.error().code.starts_with("OPS-TEMPLATE-"));
    return;
  }
  for (const char* name : {"amp", "a_b", ".."}) {
    const auto planned = templates::plan_files(loaded.value(), {name, "sky130A", "5740c4a8"}, limits);
    if (!planned.ok()) {
      require(planned.error().code.starts_with("OPS-TEMPLATE-"));
      continue;
    }
    for (const auto& file : planned.value()) {
      require(templates::check_relative_path(file.dest, limits, "destination", "fuzz").ok());
    }
  }
}

void fuzz_path(std::string_view path) {
  const templates::TemplateLimits limits;
  const auto raw = templates::check_relative_path(path, limits, "destination", "fuzz");
  require(raw.ok() == templates::check_relative_path(path, limits, "destination", "fuzz").ok());
  if (raw.ok()) {
    require(!path.empty() && path.size() <= limits.max_path_bytes && path.front() != '/');
    require(path != ".." && !path.starts_with("../") && !path.ends_with("/..") &&
            path.find("/../") == std::string_view::npos);
  }
  const std::string expanded = templates::substitute(path, {"amp", "sky130A", "5740c4a8"});
  (void)templates::check_relative_path(expanded, limits, "destination", "fuzz");
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, rest] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  if ((mode & 1U) == 0U) {
    fuzz_manifest(rest);
  } else {
    fuzz_path(rest);
  }
  return 0;
}
