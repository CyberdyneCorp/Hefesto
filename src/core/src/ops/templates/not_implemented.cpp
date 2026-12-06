// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the template contract (OPS-NOTIMPL-001 until PROJECT
// lands it).
//
// Owner: PROJECT (stub by SCAFFOLD).

#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/templates/templates.hpp"

namespace hefesto::ops::templates {

diag::Outcome<Template> read_template(const platform::Path& /*folder*/, const TemplateLimits& /*limits*/) {
  return not_implemented("project templates");
}

Registry Registry::builtin() {
  return Registry{};
}

std::vector<const Template*> Registry::list(std::string_view /*pdk*/) const {
  return {};
}

const Template* Registry::find(std::string_view /*id*/) const {
  return nullptr;
}

diag::Status instantiate(const Template& /*tmpl*/, const Substitutions& /*values*/, const platform::Path& /*target*/,
                         platform::FileSystem& /*fs*/) {
  return not_implemented("template instantiation");
}

}  // namespace hefesto::ops::templates
