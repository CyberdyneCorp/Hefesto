// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// yaml::parse: the bounded line scanner of the info.yaml subset
// (Q-TAPEOUT-23, limits of Q-TAPEOUT-24; openspec/changes/m13-tapeout-shuttle
// design.md D6). Lines are checked against the limits and classified first;
// then block mappings and sequences are read by indentation, recursion
// bounded by Limits::max_depth. Every scalar keeps its source span so the
// writer can rewrite only edited spans.
//
// Owner: META.

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "tapeout/shuttle/meta/yaml/scalar.hpp"

namespace hefesto::tapeout::shuttle::yaml {

namespace {

enum class LineKind : std::uint8_t { blank, content, doc_start, doc_end };

struct Line {
  std::size_t begin = 0;   // first byte of the line
  std::size_t end = 0;     // end of its text, line end excluded
  std::size_t indent = 0;  // leading spaces
  std::size_t number = 0;  // 1-based
  LineKind kind = LineKind::blank;
};

/// Where a value token stands: after `key:` or after a sequence `-`.
enum class Context : std::uint8_t { mapping_value, sequence_item };

bool is_blank(char c) noexcept {
  return c == ' ' || c == '\t';
}

/// A control character the subset refuses: C0 other than tab, and DEL
/// (Q-TAPEOUT-103 (f)).
bool is_refused_control(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return (u < 0x20U && c != '\t') || u == 0x7FU;
}

class Scanner {
 public:
  Scanner(std::string_view text, const Limits& limits) : text_(text), limits_(limits) {}

  diag::Outcome<Node> run() {
    if (!split_lines() || !check_document_markers()) {
      return *error_;
    }
    Node root;
    const Line* first = peek();
    if (first != nullptr && !parse_block(first->indent, 1, root)) {
      return *error_;
    }
    if (const Line* rest = peek(); rest != nullptr) {
      return fail_value("TAPEOUT-SHUTTLE-210", rest->number, "unexpected line after the document's top-level collection");
    }
    return root;
  }

 private:
  std::string_view text_;
  const Limits& limits_;
  std::vector<Line> lines_;
  std::size_t next_ = 0;
  std::size_t last_end_ = 0;
  std::optional<diag::Diagnostic> error_;

  // ---- errors ----------------------------------------------------------

  bool fail(std::string_view code, std::size_t line, std::string_view message) {
    std::string text = "info.yaml";
    if (line != 0) {
      text += " line " + std::to_string(line);
    }
    text += ": ";
    text += message;
    error_ = diag::make(code, std::move(text), diag::SourceLocation{"", static_cast<std::uint32_t>(line)});
    return false;
  }

  diag::Diagnostic fail_value(std::string_view code, std::size_t line, std::string_view message) {
    fail(code, line, message);
    return *error_;
  }

  // ---- lines -----------------------------------------------------------

  bool split_lines() {
    if (text_.size() > limits_.max_bytes) {
      return fail("TAPEOUT-SHUTTLE-201", 0,
                  "the file is " + std::to_string(text_.size()) + " bytes, over the size limit of " +
                      std::to_string(limits_.max_bytes) + " bytes");
    }
    std::size_t begin = text_.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    std::size_t number = 0;
    while (begin < text_.size()) {
      const std::size_t nl = std::min(text_.find('\n', begin), text_.size());
      if (++number > limits_.max_lines) {
        return fail("TAPEOUT-SHUTTLE-202", number,
                    "more than the line limit of " + std::to_string(limits_.max_lines) + " lines");
      }
      std::size_t end = nl;
      if (end > begin && text_[end - 1] == '\r') {
        --end;
      }
      if (!add_line(begin, end, number)) {
        return false;
      }
      begin = nl + 1;
    }
    return true;
  }

  bool add_line(std::size_t begin, std::size_t end, std::size_t number) {
    if (end - begin > limits_.max_line_bytes) {
      return fail("TAPEOUT-SHUTTLE-203", number,
                  "the line is " + std::to_string(end - begin) + " bytes, over the line-length limit of " +
                      std::to_string(limits_.max_line_bytes) + " bytes");
    }
    const std::string_view body = text_.substr(begin, end - begin);
    if (std::any_of(body.begin(), body.end(), is_refused_control)) {
      return fail("TAPEOUT-SHUTTLE-210", number, "a control character is not allowed");
    }
    Line line{begin, end, 0, number, LineKind::blank};
    if (!classify(body, line)) {
      return false;
    }
    lines_.push_back(line);
    return true;
  }

  /// The line switch of the scanner (design D6): blank or comment, `---`,
  /// `...`, a directive, or content.
  bool classify(std::string_view body, Line& line) {
    const std::size_t spaces = body.find_first_not_of(' ');
    const std::size_t ws = body.find_first_not_of(" \t");
    if (ws == std::string_view::npos || body[ws] == '#') {
      return true;  // blank or comment-only line
    }
    if (ws != spaces) {
      return fail("TAPEOUT-SHUTTLE-210", line.number, "a tab in the indentation is not allowed");
    }
    line.indent = spaces;
    const std::string_view rest = body.substr(spaces);
    const bool marker_end = rest.size() == 3 || is_blank(rest.size() > 3 ? rest[3] : ' ');
    switch (spaces == 0 ? rest.front() : '\0') {
      case '%':
        return fail("TAPEOUT-SHUTTLE-211", line.number, "directives (`%`) are not supported");
      case '-':
      case '.':
        if (marker_end && (rest.starts_with("---") || rest.starts_with("..."))) {
          return classify_marker(rest, line);
        }
        break;
      default:
        break;
    }
    line.kind = LineKind::content;
    return true;
  }

  bool classify_marker(std::string_view rest, Line& line) {
    const std::size_t after = rest.find_first_not_of(" \t", 3);
    if (after != std::string_view::npos && rest[after] != '#') {
      return fail("TAPEOUT-SHUTTLE-211", line.number, "content on a document marker line is not supported");
    }
    line.kind = rest.front() == '-' ? LineKind::doc_start : LineKind::doc_end;
    return true;
  }

  /// One document: an optional `---` before any content, an optional `...`
  /// after it; a second `---` is a second document.
  bool check_document_markers() {
    bool started = false;
    bool content = false;
    bool ended = false;
    for (Line& line : lines_) {
      if (line.kind == LineKind::doc_start && (started || content || ended)) {
        return fail("TAPEOUT-SHUTTLE-208", line.number, "a second document (`---`) is not supported");
      }
      if (line.kind == LineKind::content && ended) {
        return fail("TAPEOUT-SHUTTLE-210", line.number, "content after the document end marker `...`");
      }
      started = started || line.kind == LineKind::doc_start;
      ended = ended || line.kind == LineKind::doc_end;
      content = content || line.kind == LineKind::content;
    }
    std::erase_if(lines_, [](const Line& line) { return line.kind != LineKind::content; });
    return true;
  }

  [[nodiscard]] const Line* peek() const noexcept { return next_ < lines_.size() ? &lines_[next_] : nullptr; }

  const Line& consume() {
    const Line& line = lines_[next_++];
    last_end_ = line.end;
    return line;
  }

  [[nodiscard]] bool is_item(const Line& line) const noexcept {
    const std::size_t at = line.begin + line.indent;
    return text_[at] == '-' && (at + 1 == line.end || is_blank(text_[at + 1]));
  }

  // ---- blocks ----------------------------------------------------------

  bool check_depth(std::size_t depth) {
    if (depth <= limits_.max_depth) {
      return true;
    }
    return fail("TAPEOUT-SHUTTLE-204", peek()->number,
                "nesting depth " + std::to_string(depth) + " is over the depth limit of " +
                    std::to_string(limits_.max_depth));
  }

  bool parse_block(std::size_t indent, std::size_t depth, Node& out) {
    if (!check_depth(depth)) {
      return false;
    }
    return is_item(*peek()) ? parse_sequence(indent, depth, out) : parse_mapping(indent, depth, out);
  }

  bool parse_mapping(std::size_t indent, std::size_t depth, Node& out) {
    out.kind = NodeKind::mapping;
    out.indent = indent;
    out.line = peek()->number;
    while (const Line* line = peek()) {
      if (line->indent < indent) {
        break;
      }
      if (line->indent > indent) {
        return fail("TAPEOUT-SHUTTLE-210", line->number, "unexpected indentation");
      }
      if (is_item(*line)) {
        return fail("TAPEOUT-SHUTTLE-210", line->number, "a sequence item where a mapping key is expected");
      }
      if (!parse_entry(depth, out)) {
        return false;
      }
    }
    out.source_entries = out.keys.size();
    return true;
  }

  bool parse_entry(std::size_t depth, Node& mapping) {
    const Line& line = consume();
    std::string key;
    std::size_t after_colon = 0;
    if (!parse_key(line, key, after_colon)) {
      return false;
    }
    if (mapping.find(key) != nullptr) {
      return fail("TAPEOUT-SHUTTLE-212", line.number, "duplicate key `" + key + "`");
    }
    Node value;
    if (!parse_value(line, after_colon, Context::mapping_value, depth, value)) {
      return false;
    }
    mapping.keys.push_back(std::move(key));
    mapping.children.push_back(std::move(value));
    mapping.append_at = last_end_;
    return true;
  }

  bool parse_sequence(std::size_t indent, std::size_t depth, Node& out) {
    out.kind = NodeKind::sequence;
    out.indent = indent;
    out.line = peek()->number;
    while (const Line* line = peek()) {
      if (line->indent < indent || (line->indent == indent && !is_item(*line))) {
        break;
      }
      if (line->indent > indent) {
        return fail("TAPEOUT-SHUTTLE-210", line->number, "unexpected indentation");
      }
      const Line& item = consume();
      Node value;
      if (!parse_value(item, item.begin + item.indent + 1, Context::sequence_item, depth, value)) {
        return false;
      }
      out.children.push_back(std::move(value));
    }
    return true;
  }

  /// The value after `key:` or `-` at `pos`: an inline token, or a nested
  /// block on the following lines, or an empty null.
  bool parse_value(const Line& line, std::size_t pos, Context context, std::size_t depth, Node& out) {
    if (!parse_inline(line, pos, context, out)) {
      return false;
    }
    const Line* next = peek();
    const bool empty = out.kind == NodeKind::null && out.span.begin == out.span.end;
    if (!empty) {
      if (next != nullptr && next->indent > line.indent) {
        return fail("TAPEOUT-SHUTTLE-211", next->number,
                    "a more-indented line continues the value of line " + std::to_string(line.number) +
                        " (multi-line values are not supported)");
      }
      return true;
    }
    if (next != nullptr && next->indent > line.indent) {
      return parse_block(next->indent, depth + 1, out);
    }
    if (next != nullptr && context == Context::mapping_value && next->indent == line.indent && is_item(*next)) {
      return check_depth(depth + 1) && parse_sequence(line.indent, depth + 1, out);
    }
    return true;
  }

  // ---- tokens ----------------------------------------------------------

  /// The error for a value or key starting with `c` (followed by `next`),
  /// or nullopt when `c` starts a plain or quoted scalar.
  bool indicator(const Line& line, char c, char next, Context context, bool& refused) {
    refused = true;
    const bool spaced = is_blank(next) || next == '\0';
    switch (c) {
      case '&': return fail("TAPEOUT-SHUTTLE-205", line.number, "anchors (`&`) are not supported");
      case '*': return fail("TAPEOUT-SHUTTLE-206", line.number, "aliases (`*`) are not supported");
      case '!': return fail("TAPEOUT-SHUTTLE-207", line.number, "tags (`!`) are not supported");
      case '|':
      case '>': return fail("TAPEOUT-SHUTTLE-211", line.number, "block scalars (`|`, `>`) are not supported");
      case ',':
      case ']':
      case '}':
      case '@':
      case '`':
      case '%':
      case '#': return fail("TAPEOUT-SHUTTLE-210", line.number, std::string{"a value cannot start with `"} + c + "`");
      case '?':
      case ':':
      case '-':
        if (spaced) {
          return refuse_spaced(line, c, context);
        }
        break;
      default: break;
    }
    refused = false;
    return true;
  }

  bool refuse_spaced(const Line& line, char c, Context context) {
    if (c == '?') {
      return fail("TAPEOUT-SHUTTLE-211", line.number, "complex keys (`?`) are not supported");
    }
    if (c == '-' && context == Context::sequence_item) {
      return fail("TAPEOUT-SHUTTLE-211", line.number, "a sequence nested on its parent item's line is not supported");
    }
    return fail("TAPEOUT-SHUTTLE-210", line.number, std::string{"unexpected `"} + c + "`");
  }

  [[nodiscard]] char at(std::size_t pos, const Line& line) const noexcept {
    return pos < line.end ? text_[pos] : '\0';
  }

  bool parse_inline(const Line& line, std::size_t pos, Context context, Node& out) {
    const std::size_t start = pos;
    while (pos < line.end && is_blank(text_[pos])) {
      ++pos;
    }
    out.line = line.number;
    out.span = {start, start};
    if (pos == line.end || text_[pos] == '#') {
      return true;  // empty value
    }
    const char c = text_[pos];
    std::size_t end = 0;
    bool ok = false;
    if (c == '"' || c == '\'') {
      ok = parse_quoted(line, pos, out, end);
    } else if (c == '[' || c == '{') {
      ok = parse_flow(line, pos, out, end);
    } else {
      bool refused = false;
      if (!indicator(line, c, at(pos + 1, line), context, refused) || refused) {
        return false;
      }
      ok = parse_plain(line, pos, context, out, end);
    }
    return ok && check_trailing(line, end);
  }

  bool parse_quoted(const Line& line, std::size_t pos, Node& out, std::size_t& end) {
    const char quote = text_[pos];
    std::size_t i = pos + 1;
    for (; i < line.end; ++i) {
      if (quote == '"' && text_[i] == '\\') {
        ++i;
      } else if (text_[i] == quote) {
        if (quote == '\'' && i + 1 < line.end && text_[i + 1] == '\'') {
          ++i;
          continue;
        }
        break;
      }
    }
    if (i >= line.end) {
      return fail("TAPEOUT-SHUTTLE-211", line.number, "an unterminated or multi-line quoted scalar is not supported");
    }
    const std::string_view inner = text_.substr(pos + 1, i - pos - 1);
    out.kind = NodeKind::scalar;
    out.span = {pos, i + 1};
    end = i + 1;
    if (quote == '\'') {
      out.style = ScalarStyle::single_quoted;
      out.value = detail::decode_single(inner);
      return true;
    }
    out.style = ScalarStyle::double_quoted;
    if (!detail::decode_double(inner, out.value)) {
      return fail("TAPEOUT-SHUTTLE-210", line.number, "an invalid escape in a double-quoted scalar");
    }
    // Q-TAPEOUT-103 (f), -108: an escape may not bring back a control
    // character the scanner refuses raw (tab excepted).
    if (std::any_of(out.value.begin(), out.value.end(), is_refused_control)) {
      return fail("TAPEOUT-SHUTTLE-210", line.number, "an escaped control character is not allowed");
    }
    return true;
  }

  bool parse_flow(const Line& line, std::size_t pos, Node& out, std::size_t& end) {
    const char close = text_[pos] == '[' ? ']' : '}';
    std::size_t i = pos + 1;
    while (i < line.end && is_blank(text_[i])) {
      ++i;
    }
    if (i >= line.end || text_[i] != close) {
      return fail("TAPEOUT-SHUTTLE-209", line.number, "flow collections other than `[]` and `{}` are not supported");
    }
    out.kind = close == ']' ? NodeKind::sequence : NodeKind::mapping;
    out.flow = true;
    out.span = {pos, i + 1};
    end = i + 1;
    return true;
  }

  bool parse_plain(const Line& line, std::size_t pos, Context context, Node& out, std::size_t& end) {
    std::size_t stop = line.end;
    for (std::size_t i = pos + 1; i < line.end; ++i) {
      if (text_[i] == '#' && is_blank(text_[i - 1])) {
        stop = i;
        break;
      }
    }
    while (stop > pos && is_blank(text_[stop - 1])) {
      --stop;
    }
    const std::string_view value = text_.substr(pos, stop - pos);
    if (value.back() == ':' || value.find(": ") != std::string_view::npos ||
        value.find(":\t") != std::string_view::npos) {
      return context == Context::sequence_item
                 ? fail("TAPEOUT-SHUTTLE-211", line.number, "a mapping on a sequence item's line is not supported")
                 : fail("TAPEOUT-SHUTTLE-210", line.number, "a mapping value is not allowed here");
    }
    out.kind = detail::resolves_null(value) ? NodeKind::null : NodeKind::scalar;
    out.style = ScalarStyle::plain;
    out.value = std::string{value};
    out.span = {pos, stop};
    end = stop;
    return true;
  }

  bool check_trailing(const Line& line, std::size_t end) {
    std::size_t i = end;
    while (i < line.end && is_blank(text_[i])) {
      ++i;
    }
    if (i == line.end || (text_[i] == '#' && i > end)) {
      return true;
    }
    return fail("TAPEOUT-SHUTTLE-210", line.number, "unexpected text after a value");
  }

  bool parse_key(const Line& line, std::string& key, std::size_t& after_colon) {
    const std::size_t pos = line.begin + line.indent;
    const char c = text_[pos];
    if (c == '"' || c == '\'') {
      return parse_quoted_key(line, pos, key, after_colon);
    }
    if (c == '[' || c == '{') {
      return fail("TAPEOUT-SHUTTLE-209", line.number, "flow collections other than `[]` and `{}` are not supported");
    }
    bool refused = false;
    if (!indicator(line, c, at(pos + 1, line), Context::mapping_value, refused) || refused) {
      return false;
    }
    const std::size_t colon = key_colon(line, pos);
    if (colon == std::string_view::npos) {
      return fail("TAPEOUT-SHUTTLE-210", line.number, "expected `key: value`");
    }
    std::size_t key_end = colon;
    while (key_end > pos && is_blank(text_[key_end - 1])) {
      --key_end;
    }
    key = std::string{text_.substr(pos, key_end - pos)};
    after_colon = colon + 1;
    return true;
  }

  /// The `:` ending a plain key that starts at `pos`, before any comment;
  /// npos when the line has none.
  [[nodiscard]] std::size_t key_colon(const Line& line, std::size_t pos) const noexcept {
    for (std::size_t i = pos; i < line.end; ++i) {
      if (text_[i] == '#' && i > pos && is_blank(text_[i - 1])) {
        break;
      }
      if (text_[i] == ':' && (i + 1 == line.end || is_blank(text_[i + 1]))) {
        return i;
      }
    }
    return std::string_view::npos;
  }

  bool parse_quoted_key(const Line& line, std::size_t pos, std::string& key, std::size_t& after_colon) {
    Node token;
    std::size_t end = 0;
    if (!parse_quoted(line, pos, token, end)) {
      return false;
    }
    std::size_t i = end;
    while (i < line.end && is_blank(text_[i])) {
      ++i;
    }
    if (i >= line.end || text_[i] != ':' || (i + 1 < line.end && !is_blank(text_[i + 1]))) {
      return fail("TAPEOUT-SHUTTLE-210", line.number, "expected `:` after a quoted key");
    }
    key = std::move(token.value);
    after_colon = i + 1;
    return true;
  }
};

}  // namespace

diag::Outcome<Document> parse(std::string_view text, const Limits& limits) {
  Scanner scanner{text, limits};
  auto root = scanner.run();
  if (!root.ok()) {
    return root.error();
  }
  return Document{std::string{text}, std::move(root).value()};
}

}  // namespace hefesto::tapeout::shuttle::yaml
