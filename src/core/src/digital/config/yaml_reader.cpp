// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The span-keeping YAML reader of the configuration editor (readers.hpp;
// Q-DIGITAL-28). The subset: block mappings and block sequences (also a
// sequence at its key's indentation and compact `- key: value` items),
// one-line plain, single-quoted and double-quoted scalars, one-line flow
// sequences and flow mappings of scalars, and comments; one document (a
// leading `---` and a trailing `...` are accepted). Anything else (anchors,
// aliases, tags, block or multi-line scalars, nested or multi-line flow
// collections, complex keys, directives, several documents) makes the
// document read-only with DIGITAL-CONFIG-028 naming the line and the
// construct. Malformed YAML (tab indentation, bad indentation, `key: a: b`,
// a bad escape) is DIGITAL-CONFIG-001. Plain scalars resolve as PyYAML does
// (Q-DIGITAL-62).
//
// Owner: CONFIG.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::config::detail {

namespace {

struct Line {
  std::size_t number = 0;  // 1-based
  std::size_t start = 0;   // offset of the line's first byte
  std::size_t indent = 0;  // column of the content
  std::size_t begin = 0;   // offset of the content
  std::size_t end = 0;     // offset just after the content (comment and trailing blanks removed)
};

bool is_blank(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r';
}

// Where a node can start while scanning a line for its comment. A node starts
// at the content's start, after `: ` or `- `, and inside a flow collection
// after `[`, `{` or `,`; anything else continues the current scalar, so a
// quote or bracket inside a plain scalar (`A["`, `x ["y`) is plain text, and
// a `#` where a node starts opens a comment.
struct LineScan {
  bool at_node = true;
  bool after_quoted = false;  // only blanks since the end of a quoted scalar
  std::size_t flow_depth = 0;
};

// Updates `scan` past the non-blank, non-quote character content[i].
void scan_char(std::string_view content, std::size_t i, LineScan& scan) noexcept {
  const char c = content[i];
  const bool after_quoted = scan.after_quoted;
  scan.after_quoted = false;
  // The key and item readers split at `: ` and `- ` with a space (a tab there is not a separator in the
  // subset), so the scan does the same.
  const bool blank_after = i + 1 == content.size() || content[i + 1] == ' ';
  if (scan.at_node && (c == '[' || c == '{')) {
    ++scan.flow_depth;
    return;  // still at a node
  }
  if (scan.flow_depth > 0 && (c == ']' || c == '}')) {
    --scan.flow_depth;
    scan.at_node = false;
    return;
  }
  const bool in_flow = scan.flow_depth > 0;
  // In a flow collection a `:` after a quoted key is a value indicator, blanks between them or not.
  const bool mapping_colon = c == ':' && (blank_after || (in_flow && after_quoted));
  const bool sequence_dash = scan.at_node && !in_flow && c == '-' && blank_after;
  scan.at_node = (in_flow && c == ',') || mapping_colon || sequence_dash;
}

// The index just past the quoted scalar opening at content[i], or npos when
// it does not close on this line.
std::size_t skip_quoted(std::string_view content, std::size_t i) noexcept {
  const char q = content[i];
  for (std::size_t k = i + 1; k < content.size(); ++k) {
    if (q == '"' && content[k] == '\\') {
      ++k;
    } else if (content[k] == q && q == '\'' && k + 1 < content.size() && content[k + 1] == '\'') {
      ++k;
    } else if (content[k] == q) {
      return k + 1;
    }
  }
  return std::string_view::npos;
}

// The length of `content` without its comment and trailing blanks.
std::size_t content_length(std::string_view content) noexcept {
  std::size_t end = content.size();
  LineScan scan;
  for (std::size_t i = 0; i < content.size(); ++i) {
    const char c = content[i];
    // PyYAML skips a comment wherever a token starts, so a `#` where a node starts (`{"b":#c`, `[x,#y`)
    // opens a comment even without a blank before it.
    if (c == '#' && (i == 0 || is_blank(content[i - 1]) || scan.at_node)) {
      end = i;
      break;
    }
    const bool quote = scan.at_node && (c == '"' || c == '\'');
    if (quote && skip_quoted(content, i) == std::string_view::npos) {
      break;  // the scalar reader reports the unterminated quote
    }
    if (quote) {
      i = skip_quoted(content, i) - 1;
      scan.at_node = false;
      scan.after_quoted = true;
    } else if (!is_blank(c)) {
      scan_char(content, i, scan);
    }
  }
  while (end > 0 && is_blank(content[end - 1])) {
    --end;
  }
  return end;
}

bool starts_dash(std::string_view s) noexcept {
  return !s.empty() && s.front() == '-' && (s.size() == 1 || s[1] == ' ');
}

// The read-only construct a value or key starting with `c` uses, or "".
std::string_view construct_of(char c) noexcept {
  switch (c) {
    case '&': return "an anchor";
    case '*': return "an alias";
    case '!': return "a tag";
    case '|':
    case '>': return "a block (multi-line) scalar";
    default: return "";
  }
}

int hex_digit(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  const char l = static_cast<char>(c | 0x20);
  return l >= 'a' && l <= 'f' ? l - 'a' + 10 : -1;
}

void put_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// The character of a one-letter YAML double-quoted escape, or -1.
int letter_escape(char e) noexcept {
  switch (e) {
    case '0': return 0;
    case 'a': return '\a';
    case 'b': return '\b';
    case 't':
    case '\t': return '\t';
    case 'n': return '\n';
    case 'v': return '\v';
    case 'f': return '\f';
    case 'r': return '\r';
    case 'e': return 0x1B;
    case ' ': return ' ';
    case '"': return '"';
    case '/': return '/';
    case '\\': return '\\';
    default: return -1;
  }
}

// The number of hex digits of a `\x`, `\u` or `\U` escape (0 for others).
std::size_t hex_escape_digits(char e) noexcept {
  switch (e) {
    case 'x': return 2;
    case 'u': return 4;
    case 'U': return 8;
    default: return 0;
  }
}

// The code point of a named escape (`\N`, `\_`, `\L`, `\P`), or 0.
std::uint32_t named_escape(char e) noexcept {
  switch (e) {
    case 'N': return 0x85;
    case '_': return 0xA0;
    case 'L': return 0x2028;
    case 'P': return 0x2029;
    default: return 0;
  }
}

// The code point of the escape at body[k] (after the backslash), advancing
// k past it; nullopt when invalid.
std::optional<std::uint32_t> decode_escape(std::string_view body, std::size_t& k) {
  const char e = body[k];
  if (const int simple = letter_escape(e); simple >= 0) {
    return static_cast<std::uint32_t>(simple);
  }
  const std::size_t digits = hex_escape_digits(e);
  if (digits == 0) {
    const std::uint32_t named = named_escape(e);
    return named != 0 ? std::optional<std::uint32_t>{named} : std::nullopt;
  }
  if (k + digits >= body.size()) {
    return std::nullopt;
  }
  std::uint32_t cp = 0;
  for (std::size_t d = 1; d <= digits; ++d) {
    const int h = hex_digit(body[k + d]);
    if (h < 0) {
      return std::nullopt;
    }
    cp = cp * 16 + static_cast<std::uint32_t>(h);
  }
  k += digits;
  const bool bad = cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF);
  return bad ? std::nullopt : std::optional<std::uint32_t>{cp};
}

class YamlReader {
 public:
  YamlReader(std::string_view text, const ConfigLimits& limits) : text_(text), limits_(limits) {}

  diag::Outcome<ReadResult> document() {
    auto result = read();
    if (!result && result.error().code == codes::kConfigReadOnly) {
      return ReadResult{ConfigNode::mapping(), result.error()};
    }
    return result;
  }

 private:
  diag::Outcome<ReadResult> read() {
    if (auto ok = split_lines(); !ok) {
      return ok.error();
    }
    ReadResult result;
    ConfigNode& root = result.root;
    if (lines_.empty()) {
      root = ConfigNode::mapping();
      root.sourced = true;
      root.block = true;
      root.span = {text_.size(), text_.size()};
      root.line = 1;
      return result;
    }
    if (auto ok = node(lines_.front().indent, 1, root); !ok) {
      return ok.error();
    }
    if (next_ < lines_.size()) {
      return parse_error(lines_[next_].number, "unexpected indentation");
    }
    return result;
  }

  // --- lines -------------------------------------------------------------------

  // A document marker or directive line at column 0: true when the line is
  // consumed (not content).
  diag::Outcome<bool> marker(std::string_view content, std::size_t number) {
    if (content.front() == '%') {
      return read_only_error(number, "a directive");
    }
    const bool start = content == "---" || content.starts_with("--- ");
    const bool end = content == "..." || content.starts_with("... ");
    if (!start && !end) {
      return false;
    }
    if ((start && (!lines_.empty() || ended_)) || content.size() > 3) {
      return read_only_error(number, "several documents");
    }
    ended_ = ended_ || end;
    return true;
  }

  diag::Status add_line(std::size_t start, std::size_t eol, std::size_t number) {
    const std::string_view raw = text_.substr(start, eol - start);
    // A CR is a blank only as the end of the line (CRLF, or the last byte). Anywhere else YAML takes it
    // as a line break that this line-based reader does not see: the comment scan and the key and value
    // readers would disagree on where a node starts (a leading CR before `{`).
    if (const std::size_t cr = raw.find('\r'); cr != std::string_view::npos && cr + 1 < raw.size()) {
      return read_only_error(number, "a carriage return inside a line");
    }
    const std::size_t indent = std::min(raw.find_first_not_of(' '), raw.size());
    const std::string_view rest = raw.substr(indent);
    const std::size_t length = content_length(rest);
    if (length == 0) {
      return diag::Done{};
    }
    if (rest.front() == '\t') {
      return parse_error(number, "tab indentation");
    }
    const std::string_view content = rest.substr(0, length);
    if (indent == 0) {
      auto consumed = marker(content, number);
      if (!consumed) {
        return consumed.error();
      }
      if (consumed.value()) {
        return diag::Done{};
      }
    }
    if (ended_) {
      return read_only_error(number, "several documents");
    }
    lines_.push_back(Line{number, start, indent, start + indent, start + indent + length});
    return diag::Done{};
  }

  diag::Status split_lines() {
    std::size_t number = 0;
    for (std::size_t pos = 0; pos <= text_.size();) {
      const std::size_t eol = std::min(text_.find('\n', pos), text_.size());
      if (auto ok = add_line(pos, eol, ++number); !ok) {
        return ok;
      }
      pos = eol + 1;
    }
    return diag::Done{};
  }

  // --- structure ---------------------------------------------------------------

  void consume() {
    consumed_end_ = lines_[next_].end;
    ++next_;
  }

  [[nodiscard]] std::string_view content(const Line& line) const {
    return text_.substr(line.begin, line.end - line.begin);
  }

  diag::Status node(std::size_t indent, std::size_t depth, ConfigNode& out) {
    if (depth > limits_.depth) {
      return limit_error(limits_, "nesting depth", depth, limits_.depth);
    }
    const Line& line = lines_[next_];
    out.sourced = true;
    out.line = line.number;
    if (starts_dash(content(line))) {
      return sequence(indent, depth, out);
    }
    auto key = entry_key(line);
    if (!key) {
      return key.error();
    }
    if (key.value().has_value()) {
      return mapping(indent, depth, out);
    }
    if (depth > 1) {
      return read_only_error(line.number, "a multi-line scalar");  // a value on the line after its key
    }
    consume();
    return inline_value(out, line.begin, line.end, line.number, depth);  // a top level that is not a mapping
  }

  // A line deeper than `indent` right after an inline value continues it.
  diag::Status no_continuation(std::size_t indent) {
    if (next_ < lines_.size() && lines_[next_].indent > indent) {
      return read_only_error(lines_[next_].number, "a multi-line scalar");
    }
    return diag::Done{};
  }

  struct Key {
    std::string text;
    Span span;
    std::size_t colon = 0;  // offset of the `:`
  };

  // The key of a `key: value` line; nullopt when the line is not an entry.
  diag::Outcome<std::optional<Key>> entry_key(const Line& line) const {
    const std::string_view s = content(line);
    if (s.starts_with("? ") || s == "?") {
      return read_only_error(line.number, "a complex key");
    }
    if (s.front() == '&' || s.front() == '*' || s.front() == '!') {
      return read_only_error(line.number, std::string{construct_of(s.front())});
    }
    if (s.front() == '[' || s.front() == '{' || s.front() == '|' || s.front() == '>') {
      return std::optional<Key>{};
    }
    return s.front() == '"' || s.front() == '\'' ? quoted_key(line, s) : plain_key(line, s);
  }

  diag::Outcome<std::optional<Key>> quoted_key(const Line& line, std::string_view s) const {
    const std::size_t past = skip_quoted(s, 0);
    if (past == std::string_view::npos) {
      return std::optional<Key>{};  // a scalar line; the value reader reports it
    }
    std::size_t colon = past;
    while (colon < s.size() && s[colon] == ' ') {
      ++colon;
    }
    if (colon >= s.size() || s[colon] != ':' || (colon + 1 < s.size() && s[colon + 1] != ' ')) {
      return std::optional<Key>{};
    }
    auto decoded = decode_quoted(s.substr(0, past), line.number);
    if (!decoded) {
      return decoded.error();
    }
    return std::optional<Key>{Key{std::move(decoded).value(), {line.begin, line.begin + past}, line.begin + colon}};
  }

  diag::Outcome<std::optional<Key>> plain_key(const Line& line, std::string_view s) const {
    for (std::size_t i = 0; i < s.size(); ++i) {
      if (s[i] == ':' && (i + 1 == s.size() || s[i + 1] == ' ')) {
        std::size_t end = i;
        while (end > 0 && s[end - 1] == ' ') {
          --end;
        }
        if (end == 0) {
          return parse_error(line.number, "a mapping entry without a key");
        }
        return std::optional<Key>{Key{std::string{s.substr(0, end)}, {line.begin, line.begin + end}, line.begin + i}};
      }
    }
    return std::optional<Key>{};
  }

  diag::Status mapping(std::size_t indent, std::size_t depth, ConfigNode& out) {
    out.kind = NodeKind::mapping;
    out.block = true;
    out.indent = indent;
    out.span.begin = lines_[next_].begin;
    while (next_ < lines_.size() && lines_[next_].indent == indent) {
      if (auto ok = mapping_entry(indent, depth, out); !ok) {
        return ok;
      }
    }
    out.span.end = consumed_end_;
    return diag::Done{};
  }

  diag::Status mapping_entry(std::size_t indent, std::size_t depth, ConfigNode& out) {
    const Line line = lines_[next_];
    auto key = entry_key(line);
    if (!key) {
      return key.error();
    }
    if (!key.value().has_value()) {
      return parse_error(line.number, "expected `key: value`");
    }
    if (++keys_ > limits_.keys) {
      return limit_error(limits_, "key count", keys_, limits_.keys);
    }
    ConfigNode child;
    child.key = std::move(key.value()->text);
    child.key_span = key.value()->span;
    child.after_key = key.value()->colon + 1;
    consume();
    std::size_t value_begin = child.after_key;
    while (value_begin < line.end && text_[value_begin] == ' ') {
      ++value_begin;
    }
    if (auto ok = member_value(child, line, value_begin, indent, depth, true); !ok) {
      return ok;
    }
    out.items.push_back(std::move(child));
    return diag::Done{};
  }

  // The value of a member or item whose line is consumed: inline text, a
  // nested block, a sequence at the key's indentation (mappings only) or null.
  diag::Status member_value(ConfigNode& child, const Line& line, std::size_t value_begin, std::size_t indent,
                            std::size_t depth, bool in_mapping) {
    child.sourced = true;
    child.line = line.number;
    if (value_begin < line.end) {
      if (auto ok = inline_value(child, value_begin, line.end, line.number, depth + 1); !ok) {
        return ok;
      }
      return no_continuation(indent);
    }
    const bool deeper = next_ < lines_.size() && lines_[next_].indent > indent;
    const bool same_seq = in_mapping && next_ < lines_.size() && lines_[next_].indent == indent &&
                          starts_dash(content(lines_[next_]));
    if (deeper) {
      return node(lines_[next_].indent, depth + 1, child);
    }
    if (same_seq) {
      return sequence(indent, depth + 1, child);
    }
    child.kind = NodeKind::null;
    child.span = {child.after_key, child.after_key};
    return diag::Done{};
  }

  diag::Status sequence(std::size_t indent, std::size_t depth, ConfigNode& out) {
    if (depth > limits_.depth) {
      return limit_error(limits_, "nesting depth", depth, limits_.depth);
    }
    out.kind = NodeKind::list;
    out.block = true;
    out.indent = indent;
    out.sourced = true;
    out.line = lines_[next_].number;
    out.span.begin = lines_[next_].begin;
    while (next_ < lines_.size() && lines_[next_].indent == indent && starts_dash(content(lines_[next_]))) {
      if (auto ok = sequence_item(indent, depth, out); !ok) {
        return ok;
      }
    }
    out.span.end = consumed_end_;
    return diag::Done{};
  }

  diag::Status sequence_item(std::size_t indent, std::size_t depth, ConfigNode& out) {
    Line& line = lines_[next_];
    ConfigNode item;
    item.sourced = true;
    item.line = line.number;
    item.after_key = line.begin + 1;
    std::size_t begin = item.after_key;
    while (begin < line.end && text_[begin] == ' ') {
      ++begin;
    }
    if (begin < line.end && compact(line, begin)) {
      line.indent = begin - line.start;  // `- key: value` or `- - x`: a node at the content column
      line.begin = begin;
      if (auto ok = node(line.indent, depth + 1, item); !ok) {
        return ok;
      }
    } else {
      const Line copy = line;
      consume();
      if (auto ok = member_value(item, copy, begin, indent, depth, false); !ok) {
        return ok;
      }
    }
    out.items.push_back(std::move(item));
    return diag::Done{};
  }

  // True when the item text at `begin` is a nested sequence or mapping entry.
  bool compact(const Line& line, std::size_t begin) const {
    Line probe = line;
    probe.begin = begin;
    if (starts_dash(content(probe))) {
      return true;
    }
    auto key = entry_key(probe);
    return !key || key.value().has_value();  // an error is reported by the node reader
  }

  // --- scalars and flow collections ----------------------------------------------

  diag::Outcome<std::string> decode_quoted(std::string_view quoted, std::size_t number) const {
    const char q = quoted.front();
    const std::string_view body = quoted.substr(1, quoted.size() - 2);
    std::string out;
    for (std::size_t k = 0; k < body.size(); ++k) {
      if (q == '\'' && body[k] == '\'') {
        ++k;  // '' is one quote
        out += '\'';
      } else if (q == '"' && body[k] == '\\') {
        if (++k >= body.size()) {
          return parse_error(number, "a bad escape in a double-quoted scalar");
        }
        const auto cp = decode_escape(body, k);
        if (!cp) {
          return parse_error(number, "a bad escape in a double-quoted scalar");
        }
        put_utf8(out, *cp);
      } else {
        out += body[k];
      }
    }
    return out;
  }

  // A quoted scalar at [b, e): its end offset.
  diag::Outcome<std::size_t> quoted(ConfigNode& out, std::size_t b, std::size_t e, std::size_t number) const {
    const std::string_view s = text_.substr(b, e - b);
    const std::size_t past = skip_quoted(s, 0);
    if (past == std::string_view::npos) {
      return read_only_error(number, "a multi-line quoted scalar");
    }
    auto decoded = decode_quoted(s.substr(0, past), number);
    if (!decoded) {
      return decoded.error();
    }
    out.kind = NodeKind::string;
    out.text = std::move(decoded).value();
    return b + past;
  }

  diag::Status inline_value(ConfigNode& out, std::size_t b, std::size_t e, std::size_t number, std::size_t depth) {
    out.sourced = true;
    out.line = number;
    out.span.begin = b;
    const char c = text_[b];
    if (const std::string_view construct = construct_of(c); !construct.empty()) {
      return read_only_error(number, std::string{construct});
    }
    if (c == '@' || c == '`') {
      return parse_error(number, std::string{"a plain scalar cannot start with '"} + c + "'");
    }
    if (c == '[' || c == '{') {
      return flow(out, b, e, number, depth);
    }
    if (c == '"' || c == '\'') {
      auto end = quoted(out, b, e, number);
      if (!end) {
        return end.error();
      }
      if (end.value() != e) {
        return parse_error(number, "text after a quoted scalar");
      }
      out.span.end = e;
      return diag::Done{};
    }
    const std::string_view plain = text_.substr(b, e - b);
    if (plain.find(": ") != std::string_view::npos || plain.back() == ':') {
      return parse_error(number, "a mapping value is not allowed here");
    }
    out.kind = yaml_plain_kind(plain);
    out.text = std::string{plain};
    out.span.end = e;
    return diag::Done{};
  }

  // --- flow ------------------------------------------------------------------------

  // Spaces and tabs, as the comment scan (content_length) and PyYAML skip
  // them in a flow collection: a quote after `{<tab>` opens a quoted scalar
  // there, so the reader must not take it into a plain one whose ` #...`
  // the scan never saw as a comment (fuzz_flow_config, nightly run 51490771583).
  void skip_spaces(std::size_t& p, std::size_t e) const noexcept {
    while (p < e && (text_[p] == ' ' || text_[p] == '\t')) {
      ++p;
    }
  }

  // A plain scalar inside a flow collection, ending before `,`, a bracket or
  // (in a mapping key) `: `.
  diag::Status flow_plain(ConfigNode& out, std::size_t& p, std::size_t e, bool key) const {
    const std::size_t b = p;
    while (p < e && std::string_view{",[]{}"}.find(text_[p]) == std::string_view::npos &&
           !(key && text_[p] == ':' && (p + 1 == e || text_[p + 1] == ' ' || text_[p + 1] == ','))) {
      ++p;
    }
    std::size_t end = p;
    while (end > b && is_blank(text_[end - 1])) {  // trailing tabs too, as in block style and PyYAML
      --end;
    }
    out.sourced = true;
    out.span = {b, end};
    out.text = std::string{text_.substr(b, end - b)};
    out.kind = yaml_plain_kind(out.text);
    return diag::Done{};
  }

  diag::Status flow_scalar(ConfigNode& out, std::size_t& p, std::size_t e, std::size_t number, bool key) const {
    const char c = text_[p];
    if (c == '[' || c == '{') {
      return read_only_error(number, "a nested flow collection");
    }
    if (const std::string_view construct = construct_of(c); !construct.empty()) {
      return read_only_error(number, std::string{construct});
    }
    if (c != '"' && c != '\'') {
      return flow_plain(out, p, e, key);
    }
    out.sourced = true;
    out.span.begin = p;
    auto end = quoted(out, p, e, number);
    if (!end) {
      return end.error();
    }
    p = end.value();
    out.span.end = p;
    return diag::Done{};
  }

  // One `key: value` (or `key`) of a flow mapping at p.
  diag::Status flow_member(ConfigNode& out, std::size_t& p, std::size_t e, std::size_t number) {
    if (++keys_ > limits_.keys) {
      return limit_error(limits_, "key count", keys_, limits_.keys);
    }
    ConfigNode key;
    if (auto ok = flow_scalar(key, p, e, number, true); !ok) {
      return ok;
    }
    ConfigNode child;
    child.key = key.text;
    child.key_span = key.span;
    skip_spaces(p, e);
    child.sourced = true;
    child.line = number;
    if (p < e && text_[p] == ':') {
      child.after_key = ++p;
      skip_spaces(p, e);
      if (p < e && text_[p] != ',' && text_[p] != '}') {
        if (auto ok = flow_scalar(child, p, e, number, false); !ok) {
          return ok;
        }
        child.line = number;
        out.items.push_back(std::move(child));
        return diag::Done{};
      }
    } else {
      child.after_key = p;
    }
    child.kind = NodeKind::null;
    child.span = {p, p};
    out.items.push_back(std::move(child));
    return diag::Done{};
  }

  diag::Status flow_entry(ConfigNode& out, std::size_t& p, std::size_t e, std::size_t number, bool map) {
    if (map) {
      return flow_member(out, p, e, number);
    }
    ConfigNode item;
    if (auto ok = flow_scalar(item, p, e, number, false); !ok) {
      return ok;
    }
    item.line = number;
    out.items.push_back(std::move(item));
    return diag::Done{};
  }

  // After a flow entry: a `,` (consumed) or the closing bracket (left).
  diag::Status flow_separator(std::size_t& p, std::size_t e, std::size_t number, char close) {
    skip_spaces(p, e);
    if (p < e && text_[p] == ',') {
      ++p;
    } else if (p < e && text_[p] != close) {
      return parse_error(number, std::string{"expected ',' or '"} + close + "' in a flow collection");
    }
    return diag::Done{};
  }

  diag::Status flow(ConfigNode& out, std::size_t b, std::size_t e, std::size_t number, std::size_t depth) {
    if (depth > limits_.depth) {
      return limit_error(limits_, "nesting depth", depth, limits_.depth);
    }
    const bool map = text_[b] == '{';
    const char close = map ? '}' : ']';
    out.kind = map ? NodeKind::mapping : NodeKind::list;
    std::size_t p = b + 1;
    for (;;) {
      skip_spaces(p, e);
      if (p >= e) {
        return read_only_error(number, "a multi-line flow collection");
      }
      if (text_[p] == close) {
        break;
      }
      if (text_[p] == ',') {
        return parse_error(number, "an empty entry in a flow collection");
      }
      if (auto ok = flow_entry(out, p, e, number, map); !ok) {
        return ok;
      }
      if (auto ok = flow_separator(p, e, number, close); !ok) {
        return ok;
      }
    }
    if (p + 1 != e) {
      return parse_error(number, "text after a flow collection");
    }
    out.span.end = e;
    return diag::Done{};
  }

  std::string_view text_;
  const ConfigLimits& limits_;
  std::vector<Line> lines_;
  std::size_t next_ = 0;
  std::size_t keys_ = 0;
  std::size_t consumed_end_ = 0;
  bool ended_ = false;
};

bool all_of(std::string_view s, std::string_view set) noexcept {
  return !s.empty() && s.find_first_not_of(set) == std::string_view::npos;
}

constexpr std::string_view kDigits = "0123456789";
constexpr std::string_view kDigitsUnderscore = "0123456789_";

bool starts_with_digit(std::string_view s, char first = '0') noexcept {
  return !s.empty() && s.front() >= first && s.front() <= '9';
}

// Removes a leading sign; true when there was one.
bool strip_sign(std::string_view& s) noexcept {
  if (!s.empty() && (s.front() == '-' || s.front() == '+')) {
    s.remove_prefix(1);
    return true;
  }
  return false;
}

// PyYAML's sexagesimal tail (?::[0-5]?[0-9])+, the whole of `s`.
bool sexagesimal_tail(std::string_view s) noexcept {
  if (s.empty()) {
    return false;
  }
  while (!s.empty()) {
    const std::size_t next = s.find(':', 1);
    const std::string_view group = s.substr(1, next == std::string_view::npos ? std::string_view::npos : next - 1);
    const bool sixty = (group.size() == 1 && starts_with_digit(group)) ||
                       (group.size() == 2 && group.front() >= '0' && group.front() <= '5' && starts_with_digit(group.substr(1)));
    if (s.front() != ':' || !sixty) {
      return false;
    }
    s = next == std::string_view::npos ? std::string_view{} : s.substr(next);
  }
  return true;
}

// [<first>-9][0-9_]* followed by a sexagesimal tail.
bool sexagesimal(std::string_view s, char first) noexcept {
  const std::size_t colon = s.find(':');
  return colon != std::string_view::npos && starts_with_digit(s, first) &&
         all_of(s.substr(0, colon), kDigitsUnderscore) && sexagesimal_tail(s.substr(colon));
}

// PyYAML's int: [-+]?0b[0-1_]+ | [-+]?0[0-7_]+ | [-+]?(0|[1-9][0-9_]*) |
// [-+]?0x[0-9a-fA-F_]+ | [-+]?[1-9][0-9_]*(?::[0-5]?[0-9])+
bool yaml_int(std::string_view s) noexcept {
  strip_sign(s);
  if (s == "0") {
    return true;
  }
  if (s.starts_with("0b")) {
    return all_of(s.substr(2), "01_");
  }
  if (s.starts_with("0x")) {
    return all_of(s.substr(2), "0123456789abcdefABCDEF_");
  }
  if (s.starts_with("0")) {
    return all_of(s.substr(1), "01234567_");
  }
  return starts_with_digit(s, '1') && (all_of(s, kDigitsUnderscore) || sexagesimal(s, '1'));
}

// A float's text after its dot: [0-9_]*([eE][-+][0-9]+)?
bool float_fraction(std::string_view frac) noexcept {
  const std::size_t exp = frac.find_first_of("eE");
  if (exp != std::string_view::npos) {
    const std::string_view e = frac.substr(exp + 1);
    if (e.size() < 2 || (e.front() != '-' && e.front() != '+') || !all_of(e.substr(1), kDigits)) {
      return false;
    }
    frac = frac.substr(0, exp);
  }
  return frac.empty() || all_of(frac, kDigitsUnderscore);
}

// The part of a float before its dot: [0-9][0-9_]*, optionally with a
// sexagesimal tail; empty only without a sign (\.[0-9_]+).
bool float_whole(std::string_view whole, bool sign, std::string_view frac) noexcept {
  if (whole.empty()) {
    return !sign && !frac.empty() && (starts_with_digit(frac) || frac.front() == '_');
  }
  return starts_with_digit(whole) && (all_of(whole, kDigitsUnderscore) || sexagesimal(whole, '0'));
}

// PyYAML's float: [-+]?[0-9][0-9_]*\.[0-9_]*([eE][-+][0-9]+)? |
// \.[0-9_]+([eE][-+][0-9]+)? | [-+]?[0-9][0-9_]*(:[0-5]?[0-9])+\.[0-9_]* |
// [-+]?\.(inf|Inf|INF) | \.(nan|NaN|NAN).
bool yaml_float(std::string_view s) noexcept {
  if (s == ".nan" || s == ".NaN" || s == ".NAN") {
    return true;
  }
  const bool sign = strip_sign(s);
  if (s == ".inf" || s == ".Inf" || s == ".INF") {
    return true;
  }
  const std::size_t dot = s.find('.');
  if (dot == std::string_view::npos) {
    return false;
  }
  const std::string_view frac = s.substr(dot + 1);
  if (s.find(':') != std::string_view::npos && frac.find_first_of("eE") != std::string_view::npos) {
    return false;  // the sexagesimal form takes no exponent
  }
  return float_whole(s.substr(0, dot), sign, frac) && float_fraction(frac);
}

}  // namespace

NodeKind yaml_plain_kind(std::string_view s) noexcept {
  for (const std::string_view n : {"", "~", "null", "Null", "NULL"}) {
    if (s == n) {
      return NodeKind::null;
    }
  }
  for (const std::string_view b : {"yes", "Yes", "YES", "no", "No", "NO", "true", "True", "TRUE", "false", "False",
                                   "FALSE", "on", "On", "ON", "off", "Off", "OFF"}) {
    if (s == b) {
      return NodeKind::boolean;
    }
  }
  return yaml_int(s) || yaml_float(s) ? NodeKind::number : NodeKind::string;
}

diag::Outcome<ReadResult> read_yaml(std::string_view text, const ConfigLimits& limits) {
  return YamlReader{text, limits}.document();
}

}  // namespace hefesto::digital::config::detail
