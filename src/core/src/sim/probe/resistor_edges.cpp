// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::read_resistor_edges (see resistor_edges.hpp). Added in M9 R5.
//
// Owner: SIMPROBE.

#include "hefesto/sim/probe/resistor_edges.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

#include "hefesto/sim/deck/spice_text.hpp"

namespace hefesto::sim {

namespace {

constexpr double kMetresToMicrons = 1e6;

std::string_view trim_left(std::string_view s) {
  const std::size_t first = s.find_first_not_of(" \t\r");
  return first == std::string_view::npos ? std::string_view{} : s.substr(first);
}

bool starts_with_word(std::string_view card, std::string_view word) {
  return card.size() >= word.size() && ascii_lower(card.substr(0, word.size())) == word &&
         (card.size() == word.size() || card[word.size()] == ' ' || card[word.size()] == '\t');
}

/// Calls `on_card` with each card of `deck` outside `.control` blocks, its
/// continuation lines joined and comment lines skipped.
void for_each_card(std::span<const std::string> deck, const std::function<void(std::string_view)>& on_card) {
  std::string card;
  bool in_control = false;
  const auto flush = [&] {
    if (!card.empty()) {
      on_card(card);
      card.clear();
    }
  };
  for (const std::string& raw : deck) {
    const std::string_view line = trim_left(raw);
    if (line.empty() || line.front() == '*') {
      continue;
    }
    if (line.front() == '+') {
      if (!card.empty()) {
        card.append(" ").append(line.substr(1));
      }
      continue;
    }
    flush();
    if (in_control) {
      in_control = !starts_with_word(line, ".endc");
    } else if (starts_with_word(line, ".control")) {
      in_control = true;
    } else {
      card.assign(line);
    }
  }
  flush();
}

/// The subcircuit the `Xdut` card instantiates: its last word that is not
/// a parameter (`<name>=<value>`) or `params:`.
std::optional<std::string> dut_subcircuit(std::span<const std::string> deck) {
  std::optional<std::string> found;
  for_each_card(deck, [&](std::string_view card) {
    if (found || !starts_with_word(card, "xdut")) {
      return;
    }
    std::string last;
    std::size_t words = 0;
    for (std::size_t at = 0; at < card.size();) {
      const std::size_t begin = card.find_first_not_of(" \t", at);
      if (begin == std::string_view::npos) {
        break;
      }
      const std::size_t end = std::min(card.find_first_of(" \t", begin), card.size());
      const std::string_view word = card.substr(begin, end - begin);
      if (word.find('=') == std::string_view::npos && ascii_lower(word) != "params:") {
        last.assign(word);
        ++words;
      }
      at = end;
    }
    if (words >= 2) {
      found = std::move(last);
    }
  });
  return found;
}

std::optional<ResistorEdge> edge_of(const std::vector<std::string>& words, const NetNameMap& names) {
  if (words.size() < 4 || names.find_dut_node(words[1]) == nullptr ||
      names.find_dut_node(words[2]) == nullptr) {
    return std::nullopt;
  }
  ResistorEdge edge{words[0], words[1], words[2]};
  std::size_t value = 3;
  if (ascii_lower(words[3]) == "r" && words.size() > 4) {
    value = 4;  // `r=<value>`
  }
  const std::optional<double> ohms = parse_spice_number(words[value]);
  if (!ohms || !std::isfinite(*ohms) || *ohms == 0.0) {
    return std::nullopt;
  }
  edge.ohms = *ohms;
  for (std::size_t i = value + 1; i + 1 < words.size(); ++i) {
    if (ascii_lower(words[i]) != "w") {
      continue;
    }
    const std::optional<double> width = parse_spice_number(words[i + 1]);
    if (width && std::isfinite(*width) && *width > 0.0) {
      edge.width_um = *width * kMetresToMicrons;
    }
  }
  // M9 R7 (SIMLAYOUT): the segment geometry the preparation measured.
  if (const ResistorSegment* segment = names.find_segment(words[0])) {
    edge.width_um = edge.width_um ? edge.width_um : segment->width_um;
    edge.thickness_um = segment->thickness_um;
  }
  return edge;
}

/// Follows the `.subckt`/`.ends` nesting of a deck's cards: is_dut_card is
/// true for a card at the top level of the definition of `subckt`.
class DutScope {
 public:
  explicit DutScope(std::string subckt) : subckt_(std::move(subckt)) {}

  /// Updates the nesting with `card`; true when `card` is a DUT card.
  bool is_dut_card(std::string_view card) {
    if (starts_with_word(card, ".subckt")) {
      open(card);
      return false;
    }
    if (starts_with_word(card, ".ends")) {
      depth_ = depth_ > 0 ? depth_ - 1 : 0;
      in_dut_ = in_dut_ && depth_ > 0;
      return false;
    }
    return in_dut_ && depth_ == 1;
  }

 private:
  void open(std::string_view card) {
    if (depth_ == 0) {
      const std::vector<std::string> words = spice_tokens(card);
      in_dut_ = words.size() > 1 && ascii_lower(words[1]) == subckt_;
    }
    ++depth_;
  }

  std::string subckt_;
  int depth_ = 0;        // subcircuit definitions open around the card
  bool in_dut_ = false;  // the outermost open definition is the DUT's
};

}  // namespace

std::vector<ResistorEdge> read_resistor_edges(std::span<const std::string> deck, const NetNameMap& names) {
  std::vector<ResistorEdge> edges;
  const std::optional<std::string> dut = dut_subcircuit(deck);
  if (!dut || names.empty()) {
    return edges;
  }
  DutScope scope(ascii_lower(*dut));
  for_each_card(deck, [&](std::string_view card) {
    if (!scope.is_dut_card(card) || (card.front() != 'r' && card.front() != 'R')) {
      return;
    }
    if (std::optional<ResistorEdge> edge = edge_of(spice_tokens(card), names)) {
      edges.push_back(std::move(*edge));
    }
  });
  return edges;
}

}  // namespace hefesto::sim
