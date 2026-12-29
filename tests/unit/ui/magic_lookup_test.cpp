// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ui::magic_lookup against a direct transcription of Magic's Lookup()
// (utils/lookup.c) over every help-table entry. magic_lookup scans only the
// client's run of the table and stops at an entry's first differing letter
// (it runs twice per client on every dispatched command, the LEG-MZ-07
// instruction gate); the answers must stay Lookup()'s, under both keyword
// terminator rules (Q-SCRIPT-14).
//
// Owner: DISPATCH.

#include <catch2/catch_test_macros.hpp>

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/script/binding/keyword_rule.hpp"
#include "hefesto/ui/magic_help.hpp"

namespace {

using hefesto::ui::MagicLookup;
using hefesto::ui::MagicLookupStatus;

// Lookup(): the whole table, each entry's name cut at its terminator first.
MagicLookup reference_lookup(std::string_view client, std::string_view word) {
  MagicLookup out;
  for (const auto& e : hefesto::ui::magic_help_entries()) {
    if (e.client != client) {
      continue;
    }
    const std::string_view name = hefesto::cmd::keyword_of(e.text);
    std::size_t i = 0;
    while (i < word.size() && i < name.size() &&
           std::tolower(static_cast<unsigned char>(name[i])) == std::tolower(static_cast<unsigned char>(word[i]))) {
      ++i;
    }
    if (i < word.size()) {
      continue;
    }
    if (i == name.size()) {
      return MagicLookup{MagicLookupStatus::found, e.name};
    }
    out = out.status == MagicLookupStatus::none ? MagicLookup{MagicLookupStatus::found, e.name}
                                                : MagicLookup{MagicLookupStatus::ambiguous, {}};
  }
  return out;
}

std::string upper(std::string_view s) {
  std::string out{s};
  for (char& c : out) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return out;
}

// Every name, its prefixes, its upper-case form, longer words, the text up to
// and past a tab, and a few words no entry has.
std::vector<std::string> probe_words() {
  std::vector<std::string> words{"", "zzz", "*", "i", "ge", "id\t", "id\tOR", "iroute", "magic::box"};
  for (const auto& e : hefesto::ui::magic_help_entries()) {
    for (std::size_t n = 1; n <= e.name.size(); ++n) {
      words.emplace_back(e.name.substr(0, n));
    }
    words.push_back(upper(e.name));
    words.push_back(std::string{e.name} + "x");
    words.push_back(std::string{e.name} + " ");
    words.emplace_back(e.text.substr(0, e.text.find_first_of(" \n")));
  }
  return words;
}

}  // namespace

TEST_CASE("magic_lookup gives Lookup()'s answer for every entry, both terminator rules",
          "[cap:ui-command-dispatch][req:Command name lookup]") {
  const std::vector<std::string> words = probe_words();
  for (const bool magic_compat : {true, false}) {
    const hefesto::cmd::KeywordTerminatorScope scope{magic_compat};
    for (const std::string_view client : {"*window", "layout", "color", "nosuchclient"}) {
      for (const std::string& w : words) {
        INFO("magic-compat " << magic_compat << " client " << client << " word '" << w << "'");
        const MagicLookup want = reference_lookup(client, w);
        const MagicLookup got = hefesto::ui::magic_lookup(client, w);
        CHECK(got.status == want.status);
        CHECK(got.name == want.name);
      }
    }
  }
}

TEST_CASE("magic_lookup ends a name at a space only with magic-compat on",
          "[cap:ui-command-dispatch][req:Command name lookup][golden:UI-G-002]") {
  {
    const hefesto::cmd::KeywordTerminatorScope scope{true};
    CHECK(hefesto::ui::magic_lookup("layout", "id").status == MagicLookupStatus::ambiguous);
    CHECK(hefesto::ui::magic_lookup("layout", "ID\tOR").status == MagicLookupStatus::found);
    CHECK(hefesto::ui::magic_lookup("layout", "BOX").name == "box");
  }
  const hefesto::cmd::KeywordTerminatorScope scope{false};
  CHECK(hefesto::ui::magic_lookup("layout", "id").name == "id");
  CHECK(hefesto::ui::magic_lookup("layout", "id\tOR").status == MagicLookupStatus::none);
  CHECK(hefesto::ui::magic_lookup("nosuchclient", "box").status == MagicLookupStatus::none);
}
