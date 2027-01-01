// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off session (see hefesto/tapeout/signoff/session/session.hpp;
// design D7, Q-TAPEOUT-57, -59).
//
// Owner: ENGINE.

#include "hefesto/tapeout/signoff/session/session.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/drc/rules/cif_catalog.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/ui/line.hpp"
#include "tapeout/signoff/session/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

}  // namespace

std::string quote_word(std::string_view word) {
  std::string out = "\"";
  for (const char c : word) {
    if (c == '"' || c == '\\') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out + "\"";
}

namespace {

std::string quoted(const platform::Path& path) { return quote_word(path.generic_string()); }

bool is_oasis(const platform::Path& input) {
  const std::string ext = input.extension().generic_string();
  return ext == ".oas" || ext == ".OAS" || ext == ".oasis";
}

// "Unknown layer/datatype in <x>, layer=L type=D" -> "L/D".
std::optional<std::string> unknown_layer(std::string_view text) {
  if (text.find("Unknown layer/datatype") == std::string_view::npos) {
    return std::nullopt;
  }
  const std::size_t layer = text.find("layer=");
  const std::size_t type = text.find(" type=");
  if (layer == std::string_view::npos || type == std::string_view::npos || type < layer) {
    return std::nullopt;
  }
  return std::string{text.substr(layer + 6, type - layer - 6)} + "/" + std::string{text.substr(type + 6)};
}

}  // namespace

struct SignoffSession::Impl {
  explicit Impl(platform::PlatformServices s, const SessionOptions& options) : services(s), script(project) {
    project.compat.magic_compat = options.magic_compat;
  }

  platform::PlatformServices services;
  settings::ProjectSettings project;
  cmd::ScriptSession script;
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  std::vector<std::string> unread_layers;
  std::vector<diag::Diagnostic> last_diagnostics;
  db::CellDef* root = nullptr;
};

SignoffSession::SignoffSession(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

SignoffSession::~SignoffSession() = default;

platform::Path technology_path(const RunRequest& request) {
  return request.pdk_root / request.pdk.variant / "libs.tech" / "magic" / (request.pdk.variant + ".tech");
}

diag::Outcome<std::unique_ptr<SignoffSession>> SignoffSession::open_technology(const RunRequest& request,
                                                                               platform::PlatformServices services,
                                                                               const SessionOptions& options) {
  auto impl = std::make_unique<Impl>(services, options);
  (void)cmd::register_all_commands(impl->registry);
  impl->dispatcher = std::make_unique<cmd::Dispatcher>(impl->registry, services, impl->project, impl->script);
  impl->dispatcher->set_editor(&impl->editor);
  std::unique_ptr<SignoffSession> session{new SignoffSession(std::move(impl))};
  const platform::Path tech = technology_path(request);
  if (!services.files.exists(tech)) {
    return diag::make(session_codes::kTechnology, "technology file " + tech.generic_string() + " not found");
  }
  platform::Path name = tech;  // `tech load` appends the .tech suffix itself
  name.replace_extension();
  if (auto r = session->run("tech load " + quoted(name) + " -noprompt"); !r.ok()) {
    return diag::make(session_codes::kTechnology, "cannot load technology " + tech.generic_string() + ": " +
                                                      (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  }
  if (auto window = session->open_window(); !window.ok()) {
    return window.error();
  }
  return session;
}

diag::Outcome<std::unique_ptr<SignoffSession>> SignoffSession::open(const RunRequest& request,
                                                                    platform::PlatformServices services,
                                                                    const SessionOptions& options) {
  auto opened = open_technology(request, services, options);
  if (!opened.ok()) {
    return opened.error();
  }
  std::unique_ptr<SignoffSession> session = std::move(opened).value();
  const std::string read = is_oasis(request.input) ? "oasis read " + quoted(request.input)
                                                   : "gds maskhints yes; gds read " + quoted(request.input);
  auto r = session->run(read);
  if (!r.ok()) {
    return diag::make(session_codes::kReadBack, "cannot read back " + request.input.generic_string() + ": " +
                                                    (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  }
  std::set<std::string> unread;
  for (const auto& d : session->impl_->last_diagnostics) {
    if (auto pair = unknown_layer(d.text)) {
      unread.insert(*pair);
    }
  }
  session->impl_->unread_layers.assign(unread.begin(), unread.end());
  return session;
}

// A layout window on a scratch cell, as the CLI has one: `gds read` and
// the box commands act on the window under the default point (Q-UI-43).
diag::Status SignoffSession::open_window() {
  if (auto r = run("load signoff_scratch"); !r.ok()) {
    return diag::make(session_codes::kReadBack, "cannot create the sign-off session's scratch cell");
  }
  db::CellDef* scratch = impl_->editor.cells.find("signoff_scratch");
  if (scratch != nullptr && impl_->editor.windows.size() == 0) {
    auto frame = impl_->editor.windows.open_frame(scratch);
    if (!frame.ok()) {
      return frame.error();
    }
  }
  impl_->dispatcher->set_default_point(db::Point{100, 100});
  return diag::Done{};
}

cmd::CommandResult SignoffSession::run(std::string_view line) {
  impl_->last_diagnostics.clear();
  cmd::CommandResult last = cmd::CommandResult::success();
  for (auto& r : ui::run_command_line(*impl_->dispatcher, line, cmd::Origin::script)) {
    impl_->last_diagnostics.insert(impl_->last_diagnostics.end(), r.diagnostics.begin(), r.diagnostics.end());
    if (!r.ok()) {
      return std::move(r);
    }
    last = std::move(r);
  }
  return last;
}

diag::Outcome<db::CellDef*> SignoffSession::load_top(std::string_view top) {
  if (auto r = run("load " + quote_word(top)); !r.ok()) {
    return diag::make(session_codes::kReadBack, "cannot load " + std::string{top} + " in the sign-off session");
  }
  db::CellDef* cell = impl_->editor.cells.find(std::string{top});
  if (cell == nullptr) {
    return diag::make(session_codes::kReadBack, "cell " + std::string{top} + " is not in the read-back");
  }
  if (impl_->editor.windows.size() == 0) {
    auto frame = impl_->editor.windows.open_frame(cell);
    if (!frame.ok()) {
      return frame.error();
    }
  }
  (void)run("select top cell; expand");
  impl_->root = cell;
  return cell;
}

diag::Outcome<db::CellDef*> SignoffSession::load_saved(std::string_view top) {
  if (auto r = run("load " + quote_word(top)); !r.ok()) {
    return diag::make(session_codes::kReadBack, "cannot load the saved layout of " + std::string{top});
  }
  db::CellDef* cell = impl_->editor.cells.find(std::string{top});
  if (cell == nullptr) {
    return diag::make(session_codes::kReadBack, "cannot load the saved layout of " + std::string{top});
  }
  diag::NullSink quiet;
  cmd::CommandContext ctx(impl_->services, impl_->project, impl_->script, quiet, impl_->registry, &impl_->editor);
  const auto read = gds::load_subtree(*cell, gds::command_subtree_loader(ctx, impl_->editor), false, impl_->project.compat);
  if (!read.ok()) {
    return diag::make(session_codes::kReadBack, "cannot load the hierarchy below " + std::string{top});
  }
  return cell;
}

db::CellDef* SignoffSession::root() const noexcept { return impl_->root; }

editor::EditorState& SignoffSession::editor() noexcept { return impl_->editor; }

const std::vector<std::string>& SignoffSession::unread_layers() const noexcept { return impl_->unread_layers; }

double SignoffSession::output_scale() {
  // CIFGetOutputScale(1000), as `cif scale out` gives it (float widened
  // with magic-compat ON, Q-SCRIPT-7).
  const drc::CifStyleInfo* style = impl_->editor.drc.cif.current();
  if (style == nullptr) {
    return 1.0;
  }
  const std::int64_t numerator = std::int64_t{10} * style->scale_factor;
  const std::int64_t denominator = std::int64_t{style->expander} * 1000;
  if (impl_->project.compat.magic_compat) {
    return static_cast<double>(static_cast<float>(numerator) / static_cast<float>(denominator));
  }
  return static_cast<double>(numerator) / static_cast<double>(denominator);
}

}  // namespace hefesto::tapeout::signoff
