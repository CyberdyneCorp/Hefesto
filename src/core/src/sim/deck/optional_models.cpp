// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The optional section variables of a bundled corner table (simulation-
// corners "Bundled corner tables": gf180mcu's `<res>`, `<cap>`, ... and
// sg13g2's `<moshv>`, `<res>`, `<cap>`, `<hbt>`, `<dio>`, `<moscap>`), whose
// `.lib` line a deck gets only when the testbench uses those devices (M9 R14,
// row R14-SIM-3). A variable's devices are the `.subckt` and `.model` names
// its library section defines: the lines between `.lib <word>` and `.endl`
// of its file, and the files and sections they include, read from the PDK
// store. A deck uses a variable when one of its element cards names one of
// them.
//
// Owner: SIMDECK.

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/deck/spice_text.hpp"

namespace hefesto::sim {

namespace {

/// Crafted-input limits of the section reader (both modes; row R14-SIM-3).
constexpr std::size_t kMaxIncludeDepth = 8;
constexpr std::size_t kMaxSectionFiles = 64;
constexpr std::size_t kMaxSectionFileBytes = std::size_t{16} << 20;

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    const std::size_t stop = end == std::string::npos ? text.size() : end;
    out.push_back(text.substr(start, stop - start));
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return out;
}

/// A file name of a `.include`/`.lib` card, without quotes.
std::string unquoted(std::string word) {
  if (word.size() >= 2 && (word.front() == '"' || word.front() == '\'') && word.back() == word.front()) {
    return word.substr(1, word.size() - 2);
  }
  return word;
}

/// Reads the `.subckt`/`.model` names of one file (its section `section`,
/// or the whole file when empty) and of what it includes.
class SectionReader {
 public:
  explicit SectionReader(platform::FileSystem& files) : files_(files) {}

  void read(const std::filesystem::path& file, const std::string& section, std::size_t depth) {
    const std::string key = file.generic_string() + "\n" + ascii_lower(section);
    if (depth > kMaxIncludeDepth || visited_.size() >= kMaxSectionFiles || !visited_.insert(key).second) {
      return;
    }
    auto text = files_.read_at_most(file, kMaxSectionFileBytes);
    if (!text.ok()) {
      return;
    }
    bool inside = section.empty();
    for (const std::string& line : lines_of(text.value())) {
      inside = card(file, line, section, inside, depth);
    }
  }

  [[nodiscard]] std::vector<std::string> names() const { return {names_.begin(), names_.end()}; }

 private:
  /// One card; returns whether the next card is inside the section.
  bool card(const std::filesystem::path& file, const std::string& line, const std::string& section, bool inside,
            std::size_t depth) {
    const std::vector<std::string> words = spice_tokens(line);
    if (words.empty()) {
      return inside;
    }
    const std::string verb = ascii_lower(words.front());
    if (!section.empty() && verb == ".lib" && words.size() == 2) {
      return ascii_lower(words[1]) == ascii_lower(section);  // a section starts
    }
    if (!section.empty() && verb == ".endl") {
      return false;
    }
    if (!inside || words.size() < 2) {
      return inside;
    }
    if (verb == ".subckt" || verb == ".model") {
      names_.insert(ascii_lower(words[1]));
    } else if (verb == ".include" || verb == ".inc") {
      read(file.parent_path() / unquoted(words[1]), {}, depth + 1);
    } else if (verb == ".lib" && words.size() >= 3) {
      read(file.parent_path() / unquoted(words[1]), words[2], depth + 1);
    }
    return inside;
  }

  platform::FileSystem& files_;
  std::set<std::string> visited_;
  std::set<std::string> names_;
};

/// Whether an element card of `line` names one of `names` (sorted, lower
/// case); comment and dot cards name none.
bool names_one_of(const std::string& line, const std::vector<std::string>& names) {
  const std::vector<std::string> words = spice_tokens(line);
  if (words.empty() || words.front().starts_with('*') || words.front().starts_with('.')) {
    return false;
  }
  // The first word (the element name, or a continuation's `+`) names no device.
  return std::any_of(words.begin() + 1, words.end(), [&](const std::string& w) {
    return std::binary_search(names.begin(), names.end(), ascii_lower(w));
  });
}

}  // namespace

std::vector<OptionalModelLine> optional_model_lines_at(const ModelDescriptor& descriptor, platform::FileSystem& files,
                                                       std::string_view root, std::string_view corner) {
  std::vector<OptionalModelLine> out;
  if (!descriptor.corner_table) {
    return out;
  }
  const CornerTable& table = *descriptor.corner_table;
  const CornerDefinition* c = table.corner(corner);
  c = c != nullptr ? c : table.corner(table.default_corner);
  if (c == nullptr) {
    return out;
  }
  const std::filesystem::path dir{model_dir(descriptor, root)};
  for (const auto& [variable, word] : table.words_of(*c)) {
    const SectionVariable* v = table.variable(variable);
    const std::filesystem::path file = v != nullptr ? dir / v->file : std::filesystem::path{};
    if (v == nullptr || v->always_used || word.empty() || word == "-" || !files.exists(file)) {
      continue;
    }
    SectionReader reader(files);
    reader.read(file, word, 0);
    OptionalModelLine line{".lib \"" + file.generic_string() + "\" " + word, reader.names()};
    if (!line.names.empty()) {
      out.push_back(std::move(line));
    }
  }
  return out;
}

std::vector<std::string> used_model_lines(const std::vector<OptionalModelLine>& optional,
                                          const std::vector<std::string>& deck_lines) {
  std::vector<std::string> out;
  for (const OptionalModelLine& o : optional) {
    const bool used = std::any_of(deck_lines.begin(), deck_lines.end(),
                                  [&](const std::string& line) { return names_one_of(line, o.names); });
    if (used) {
      out.push_back(o.line);
    }
  }
  return out;
}

}  // namespace hefesto::sim
