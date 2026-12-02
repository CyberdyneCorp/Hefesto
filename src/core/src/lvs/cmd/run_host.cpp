// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The second-run rule (R3-11), the layout edit hook and the chip's document
// (see run_host.hpp).
//
// Owner: LVSCMD (LVSFLOW, M9 R4).

#include "hefesto/lvs/cmd/run_host.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <vector>

#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"

namespace hefesto::lvs {

namespace {

bool read_cell(const Session& session, const std::string& document, std::string_view cell) {
  if (document == cell) {
    return true;
  }
  const auto it = session.layout_cells.find(document);
  return it != session.layout_cells.end() && it->second.count(cell) != 0;
}

bool read_no_layout(const Session& session, const std::string& document) {
  const auto it = session.layout_cells.find(document);
  return it == session.layout_cells.end() || it->second.empty();
}

}  // namespace

SecondRun second_run(const Session& session, FrontEnd front_end) noexcept {
  if (!session.running) {
    return SecondRun::start;
  }
  return front_end == FrontEnd::gui ? SecondRun::confirm : SecondRun::refuse;
}

diag::Diagnostic busy_error(const Session& session) {
  return diag::make(cmd_codes::kBusy,
                    "An LVS run is already in progress for " + session.running.value_or(std::string{}) + ".");
}

std::string replace_question(const Session& session) {
  return "An LVS run is in progress for " + session.running.value_or(std::string{}) +
         ". Stop it and start the new run?";
}

bool answer_replace(Session& session, bool confirmed) {
  if (!confirmed || !session.running) {
    return false;
  }
  return cancel_run(session, *session.running);
}

std::size_t note_layout_edit(Session& session, std::string_view cell) {
  std::size_t marked = 0;
  for (const auto& [document, result] : session.last_results) {
    (void)result;
    if (read_cell(session, document, cell) && session.changed.insert(document).second) {
      ++marked;
    }
  }
  return marked;
}

namespace {

platform::Path normalized(std::string_view path) {
  std::error_code error;
  platform::Path absolute = std::filesystem::absolute(platform::Path{path}, error);
  return (error ? platform::Path{path} : absolute).lexically_normal();
}

bool read_input(const std::vector<Session::InputStamp>& stamps, const platform::Path& path) {
  return std::any_of(stamps.begin(), stamps.end(),
                     [&](const Session::InputStamp& stamp) { return normalized(stamp.path) == path; });
}

}  // namespace

std::size_t note_input_edit(Session& session, std::string_view path) {
  const platform::Path edited = normalized(path);
  std::size_t marked = 0;
  for (const auto& [document, stamps] : session.inputs) {
    if (session.last_results.count(document) != 0 && read_input(stamps, edited) &&
        session.changed.insert(document).second) {
      ++marked;
    }
  }
  return marked;
}

std::optional<std::string> chip_document(const Session& session, std::string_view cell) {
  if (session.last_document && read_cell(session, *session.last_document, cell)) {
    return session.last_document;
  }
  const auto found = std::find_if(session.last_results.begin(), session.last_results.end(),
                                  [&](const auto& entry) { return read_cell(session, entry.first, cell); });
  if (found != session.last_results.end()) {
    return found->first;
  }
  if (session.last_document && read_no_layout(session, *session.last_document)) {
    return session.last_document;
  }
  return std::nullopt;
}

}  // namespace hefesto::lvs
