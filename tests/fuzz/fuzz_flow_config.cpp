// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the configuration editor's span-keeping JSON and YAML
// readers and its edits (capability digital-flow-run "Configuration editor",
// "Flow input limits"; openspec/changes/m10-digital-flow design D17, tasks.md
// 8.5; Q-DIGITAL-8, -28). Byte 0 picks the format (even: JSON, odd: YAML),
// byte 1 the edited top-level key and byte 2 the new value's shape; the rest
// is the document, read under small Q-DIGITAL-18 limits. Checked:
//   - YAML without edits writes back byte for byte; JSON normalization is
//     idempotent (writing the written text again gives the same bytes);
//   - after an edit the written text reads back (not read-only), the edited
//     key holds the new value and every other top-level key whose name is
//     unique keeps its value text byte for byte;
//   - a failed edit leaves the text unchanged.
// Seeds: corpus/fuzz_flow_config/.
//
// Owner: CONFIG.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/digital/config/config.hpp"

namespace {

namespace cfg = hefesto::digital::config;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

cfg::ConfigNode new_value(std::uint8_t shape) {
  switch (shape % 6) {
    case 0: return cfg::ConfigNode::number("42.50");
    case 1: return cfg::ConfigNode::string("dir::src/a b,[c].v");
    case 2: return cfg::ConfigNode::boolean((shape & 8U) != 0);
    case 3: return cfg::ConfigNode::list({cfg::ConfigNode::string("x"), cfg::ConfigNode::string("yes")});
    case 4: {
      cfg::ConfigNode map = cfg::ConfigNode::mapping();
      map.set_member("k: v", cfg::ConfigNode::list({cfg::ConfigNode::number("1")}));
      return map;
    }
    default: return cfg::ConfigNode::null_value();
  }
}

// Each top-level key that occurs once, with its value's source text.
std::map<std::string, std::string> unique_values(const cfg::ConfigDocument& doc) {
  std::map<std::string, int> count;
  for (const cfg::ConfigNode& m : doc.root()->items) {
    ++count[m.key];
  }
  std::map<std::string, std::string> out;
  for (const cfg::ConfigNode& m : doc.root()->items) {
    if (count[m.key] == 1) {
      out[m.key] = std::string{doc.source(m)};
    }
  }
  return out;
}

void check_edit(cfg::ConfigDocument& doc, std::uint8_t key_byte, std::uint8_t shape) {
  const auto& items = doc.root()->items;
  const std::string key = items.empty() || (key_byte & 0x80U) != 0 ? std::string{"NEW_KEY"}
                                                                    : items[key_byte % items.size()].key;
  const auto before = unique_values(doc);
  const std::string text_before = doc.text();
  const cfg::ConfigNode value = new_value(shape);
  if (!doc.set({key}, value).ok()) {
    check(doc.text() == text_before);
    return;
  }
  auto again = cfg::ConfigDocument::parse(doc.to_text(), doc.format(), {});
  check(again.ok() && !again.value().read_only());
  const cfg::ConfigNode* edited = doc.get({key});
  check(edited != nullptr && edited->kind == value.kind);
  check(!value.is_scalar() || value.kind == cfg::NodeKind::null || edited->text == value.text);
  const auto after = unique_values(doc);
  for (const auto& [name, source] : before) {
    if (name != key) {
      const auto it = after.find(name);
      check(it != after.end() && it->second == source);
    }
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  if (size < 3) {
    return 0;
  }
  const auto format = (data[0] & 1U) != 0 ? cfg::ConfigFormat::yaml : cfg::ConfigFormat::json;
  cfg::ConfigLimits limits;
  limits.bytes = 256 * 1024;
  limits.depth = 16;
  limits.keys = 4096;
  const std::string text{hefesto::fuzz::as_text(data + 3, size - 3)};
  auto doc = cfg::ConfigDocument::parse(text, format, limits);
  if (!doc.ok() || doc.value().read_only()) {
    return 0;
  }
  const std::string written = doc.value().to_text();
  if (format == cfg::ConfigFormat::yaml) {
    check(written == text);
  } else {
    auto again = cfg::ConfigDocument::parse(written, format, {});
    check(again.ok() && again.value().to_text() == written);
  }
  check_edit(doc.value(), data[1], data[2]);
  return 0;
}
