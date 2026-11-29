// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `xschem search` matching and the `xschem selected_set` formats
// (capability schematic-command "xschem compatibility command", rows
// `xschem search` and `xschem selected_set`; scenario "Search result and
// selected_set formats").
//
// A search looks at the instances, wires, boxes and texts of the active
// document. The value an object offers for `<key>` is its attribute `<key>`
// (decoded, as `getprop` returns it), or for the special keys the whole
// property string (`propstring`), a text's text (`txt_ptr`) and an
// instance's symbol reference, whole symbol property string or symbol
// attribute (`cell::name`, `cell::propstring`, `cell::<attr>`). An object
// without the attribute (or a key that does not apply to its kind) offers
// none and never matches. `exact` compares the texts; `regex` runs Tcl's
// own regular expressions (`lsearch -regexp`) in the project interpreter,
// so a crafted pattern or property string cannot exhaust the stack as a
// backtracking engine can.
//
// Owner: CMD.

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/sym/symbol.hpp"
#include "hefesto/script/interp.hpp"
#include "internal.hpp"

namespace hefesto::schem::cmdimpl {

namespace {

constexpr std::string_view kCellPrefix = "cell::";

// The value of `key` in the property string `props`: the whole string for
// `propstring`, else the decoded attribute; nullopt when absent.
std::optional<std::string> attribute(const std::string& props, const std::string& key) {
  if (key == "propstring") return props;
  if (key == "txt_ptr" || key.starts_with(kCellPrefix)) return std::nullopt;
  return get_token(props, key);
}

std::optional<std::string> instance_value(const Document& doc, std::size_t i, const std::string& key,
                                          const SearchSymbol& symbol_of) {
  if (!key.starts_with(kCellPrefix)) return attribute(doc.instances[i].props, key);
  const std::string attr = key.substr(kCellPrefix.size());
  if (attr == "name") return doc.instances[i].symbol;
  const Symbol* symbol = symbol_of(i);
  if (symbol == nullptr) return std::nullopt;
  if (attr == "propstring") return symbol->property();
  return get_token(symbol->property(), attr);
}

std::optional<std::string> text_value(const TextRecord& text, const std::string& key) {
  return key == "txt_ptr" ? std::optional<std::string>{text.text} : attribute(text.props, key);
}

struct Candidate {
  ObjectRef ref;
  std::string value;
};

// Every object that offers a value for `key`, in the order instances,
// wires, boxes, texts.
std::vector<Candidate> candidates(const Document& doc, const std::string& key, const SearchSymbol& symbol_of) {
  std::vector<Candidate> out;
  const auto offer = [&out](ObjectKind kind, std::size_t i, std::optional<std::string> value) {
    if (value) out.push_back({ObjectRef{kind, i}, std::move(*value)});
  };
  for (std::size_t i = 0; i < doc.instances.size(); ++i) {
    offer(ObjectKind::instance, i, instance_value(doc, i, key, symbol_of));
  }
  for (std::size_t i = 0; i < doc.wires.size(); ++i) offer(ObjectKind::wire, i, attribute(doc.wires[i].props, key));
  for (std::size_t i = 0; i < doc.boxes.size(); ++i) offer(ObjectKind::box, i, attribute(doc.boxes[i].props, key));
  for (std::size_t i = 0; i < doc.texts.size(); ++i) offer(ObjectKind::text, i, text_value(doc.texts[i], key));
  return out;
}

bool same_text(std::string_view a, std::string_view b, bool no_case) {
  if (!no_case) return a == b;
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
  });
}

// The indices of `values` that the Tcl regular expression `pattern` finds a
// match in (`lsearch -all -regexp`).
diag::Outcome<std::vector<std::size_t>> regex_hits(script::Interpreter& interp, const cmd::Value::List& values,
                                                   const XschemSearch& search) {
  std::vector<std::string> words{"-all", "-regexp"};
  if (search.no_match_case) words.emplace_back("-nocase");
  words.push_back(cmd::Value{values}.to_string());
  words.push_back(search.value);
  const cmd::CommandResult result =
      interp.evaluate(cmd::format_command_line(cmd::Invocation{"::lsearch", words, cmd::Origin::script, std::nullopt}));
  if (!result.ok()) {
    const std::string why = result.diagnostics.empty() ? std::string{} : result.diagnostics.back().text;
    return diag::make(kUsage, "xschem search: bad regular expression: " + why);
  }
  std::vector<std::size_t> hits;
  const std::string text = result.value.to_string();
  for (std::size_t at = 0; at < text.size();) {
    std::size_t index = 0;
    const auto [end, ec] = std::from_chars(text.data() + at, text.data() + text.size(), index);
    if (ec != std::errc{}) break;
    hits.push_back(index);
    at = static_cast<std::size_t>(end - text.data()) + 1;
  }
  return hits;
}

std::string number_text(double value) {
  std::array<char, 32> buffer{};
  const int n = std::snprintf(buffer.data(), buffer.size(), "%g", value);
  return std::string(buffer.data(), static_cast<std::size_t>(std::max(n, 0)));
}

// Box `index` of `doc`'s list as `<n>` of its layer.
std::size_t index_in_layer(const Document& doc, std::size_t index) {
  const int layer = doc.boxes[index].layer;
  return static_cast<std::size_t>(std::count_if(doc.boxes.begin(), doc.boxes.begin() + static_cast<std::ptrdiff_t>(index),
                                                [layer](const BoxRecord& box) { return box.layer == layer; }));
}

void append_line(std::string& out, const std::string& line) {
  if (!out.empty()) out += '\n';
  out += line;
}

// One instance name as an element of a Tcl list, in braces as xschem
// writes it (`{R1}`). A name the braces cannot hold (unbalanced braces, or
// a backslash) takes Tcl's own list quoting instead, so the result stays a
// well-formed list (M8 round 9 fix pass: `{a}b}` was written).
std::string braced_name(const std::string& name) {
  int depth = 0;
  bool braces_hold = name.find('\\') == std::string::npos;
  for (const char c : name) {
    depth += c == '{' ? 1 : (c == '}' ? -1 : 0);
    braces_hold = braces_hold && depth >= 0;
  }
  if (braces_hold && depth == 0) return '{' + name + '}';
  return cmd::Value{cmd::Value::List{cmd::Value{name}}}.to_string();
}

}  // namespace

std::optional<XschemSearch> parse_xschem_search(std::span<const std::string> args) {
  if (args.size() < 4 || args.size() > 6 || (args[0] != "regex" && args[0] != "exact")) return std::nullopt;
  XschemSearch search;
  search.regex = args[0] == "regex";
  if (args[1] == "1" || args[1] == "0" || args[1] == "-1") {
    search.select = std::stoi(args[1]);
  } else {
    return std::nullopt;
  }
  search.key = args[2];
  search.value = args[3];
  for (const std::string& word : args.subspan(4)) {
    if (word == "no_match_case") {
      search.no_match_case = true;
    } else if (word != "nodraw") {
      return std::nullopt;
    }
  }
  return search;
}

diag::Outcome<std::vector<ObjectRef>> xschem_search_matches(script::Interpreter& interp, const Document& doc,
                                                            const XschemSearch& search,
                                                            const SearchSymbol& symbol_of) {
  const std::vector<Candidate> found = candidates(doc, search.key, symbol_of);
  std::vector<ObjectRef> matches;
  if (!search.regex) {
    for (const Candidate& c : found) {
      if (same_text(c.value, search.value, search.no_match_case)) matches.push_back(c.ref);
    }
    return matches;
  }
  if (found.empty()) return matches;
  cmd::Value::List values;
  for (const Candidate& c : found) values.emplace_back(c.value);
  const auto hits = regex_hits(interp, values, search);
  if (!hits) return hits.error();
  for (const std::size_t i : hits.value()) {
    if (i < found.size()) matches.push_back(found[i].ref);
  }
  return matches;
}

std::string selected_instance_names(const Document& doc, const Selection& selection) {
  std::string out;
  for (const ObjectRef& ref : selection) {
    if (ref.kind != ObjectKind::instance || ref.index >= doc.instances.size()) continue;
    if (!out.empty()) out += ' ';
    out += braced_name(get_token(doc.instances[ref.index].props, "name").value_or(std::string{}));
  }
  return out;
}

std::string selected_boxes(const Document& doc, const Selection& selection) {
  std::string out;
  for (const ObjectRef& ref : selection) {
    if (ref.kind != ObjectKind::box || ref.index >= doc.boxes.size()) continue;
    const BoxRecord& box = doc.boxes[ref.index];
    append_line(out, std::to_string(box.layer) + ' ' + std::to_string(index_in_layer(doc, ref.index)) + ' ' +
                         number_text(box.p1.x) + ' ' + number_text(box.p1.y) + ' ' + number_text(box.p2.x) + ' ' +
                         number_text(box.p2.y));
  }
  return out;
}

std::string selected_texts(const Document& doc, const Selection& selection) {
  std::string out;
  for (const ObjectRef& ref : selection) {
    if (ref.kind != ObjectKind::text || ref.index >= doc.texts.size()) continue;
    const TextRecord& text = doc.texts[ref.index];
    append_line(out, std::to_string(ref.index) + ' ' + number_text(text.origin.x) + ' ' + number_text(text.origin.y) +
                         ' ' + std::to_string(text.rotation) + ' ' + std::to_string(text.flip) + " {" + text.text + '}');
  }
  return out;
}

}  // namespace hefesto::schem::cmdimpl
