// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The XML pull reader (see hefesto/tapeout/signoff/xml/pull_reader.hpp;
// design D9, Q-TAPEOUT-63).
//
// Owner: LAYERS.

#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "tapeout/signoff/xml/codes.hpp"

namespace hefesto::tapeout::signoff::xml {

namespace {

bool is_space(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool is_name_start(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || u >= 0x80;
}

bool is_name_char(char c) noexcept {
  return is_name_start(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

bool all_space(std::string_view text) noexcept { return std::all_of(text.begin(), text.end(), is_space); }

// Length of the UTF-8 sequence led by `lead`, 0 when invalid.
std::size_t sequence_length(unsigned char lead) noexcept {
  if (lead < 0x80) {
    return 1;
  }
  if (lead >= 0xC2 && lead <= 0xDF) {
    return 2;
  }
  if (lead >= 0xE0 && lead <= 0xEF) {
    return 3;
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    return 4;
  }
  return 0;
}

bool valid_sequence(std::string_view text, std::size_t i, std::size_t length) noexcept {
  if (i + length > text.size()) {
    return false;
  }
  for (std::size_t k = 1; k < length; ++k) {
    if ((static_cast<unsigned char>(text[i + k]) & 0xC0U) != 0x80U) {
      return false;
    }
  }
  const auto lead = static_cast<unsigned char>(text[i]);
  const auto second = static_cast<unsigned char>(length > 1 ? text[i + 1] : 0);
  if (lead == 0xE0 && second < 0xA0) {
    return false;  // overlong
  }
  if (lead == 0xED && second >= 0xA0) {
    return false;  // surrogate
  }
  if (lead == 0xF0 && second < 0x90) {
    return false;  // overlong
  }
  return !(lead == 0xF4 && second >= 0x90);  // above U+10FFFF
}

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}

std::optional<std::uint32_t> character_reference(std::string_view body) noexcept {
  // body: "#123" or "#x1F"
  const bool hex = body.size() > 1 && (body[1] == 'x' || body[1] == 'X');
  const std::string_view digits = body.substr(hex ? 2 : 1);
  if (digits.empty() || digits.size() > 8) {
    return std::nullopt;
  }
  std::uint32_t cp = 0;
  const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), cp, hex ? 16 : 10);
  if (ec != std::errc{} || end != digits.data() + digits.size()) {
    return std::nullopt;
  }
  const bool valid = cp == 0x9 || cp == 0xA || cp == 0xD || (cp >= 0x20 && cp < 0xD800) ||
                     (cp >= 0xE000 && cp <= 0xFFFD) || (cp >= 0x10000 && cp <= 0x10FFFF);
  return valid ? std::optional<std::uint32_t>{cp} : std::nullopt;
}

std::optional<char> predefined_entity(std::string_view body) noexcept {
  if (body == "lt") {
    return '<';
  }
  if (body == "gt") {
    return '>';
  }
  if (body == "amp") {
    return '&';
  }
  if (body == "quot") {
    return '"';
  }
  if (body == "apos") {
    return '\'';
  }
  return std::nullopt;
}

}  // namespace

bool is_valid_utf8(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size()) {
    const std::size_t length = sequence_length(static_cast<unsigned char>(text[i]));
    if (length == 0 || !valid_sequence(text, i, length)) {
      return false;
    }
    i += length;
  }
  return true;
}

diag::Diagnostic PullReader::fail(std::string_view code, std::string text) {
  error_ = diag::make(code, std::move(text) + " (byte " + std::to_string(pos_) + ")");
  return *error_;
}

diag::Outcome<Event> PullReader::next() {
  if (error_) {
    return *error_;
  }
  if (!checked_utf8_) {
    checked_utf8_ = true;
    if (!is_valid_utf8(document_)) {
      return fail(codes::kUtf8, "XML document is not valid UTF-8");
    }
  }
  if (pending_end_) {
    Event event;
    event.kind = EventKind::end_element;
    event.name = std::move(*pending_end_);
    pending_end_.reset();
    return event;
  }
  return read_event();
}

diag::Outcome<Event> PullReader::read_event() {
  while (pos_ < document_.size()) {
    if (document_[pos_] == '<') {
      auto event = markup();
      if (!event.ok() || event.value().kind != EventKind::end_document) {
        return event;
      }
      continue;  // a skipped comment or processing instruction
    }
    auto text = character_data();
    if (!text.ok() || !text.value().text.empty()) {
      return text;
    }
  }
  if (!open_.empty()) {
    return fail(codes::kMalformed, "unexpected end of XML document inside <" + open_.back() + ">");
  }
  if (!seen_root_) {
    return fail(codes::kMalformed, "XML document has no root element");
  }
  return Event{};
}

diag::Status PullReader::skip_until(std::string_view terminator, std::string_view what) {
  const std::size_t end = document_.find(terminator, pos_);
  if (end == std::string_view::npos) {
    return fail(codes::kMalformed, "unterminated " + std::string{what});
  }
  pos_ = end + terminator.size();
  return diag::Done{};
}

// `<` at pos_: a tag, comment, CDATA, PI or a refused DOCTYPE. A skipped
// construct returns an end_document event, which read_event() ignores.
diag::Outcome<Event> PullReader::markup() {
  const std::string_view rest = document_.substr(pos_);
  if (rest.starts_with("<?")) {
    if (auto s = skip_until("?>", "processing instruction"); !s.ok()) {
      return s.error();
    }
    return Event{};
  }
  if (rest.starts_with("<!--")) {
    if (auto s = skip_until("-->", "comment"); !s.ok()) {
      return s.error();
    }
    return Event{};
  }
  if (rest.starts_with("<![CDATA[")) {
    return cdata();
  }
  if (rest.starts_with("<!DOCTYPE") || rest.starts_with("<!doctype")) {
    return fail(codes::kDoctype, "XML document declares a DTD (<!DOCTYPE), which is refused");
  }
  if (rest.starts_with("<!")) {
    return fail(codes::kMalformed, "unexpected markup declaration");
  }
  if (rest.starts_with("</")) {
    return end_tag();
  }
  return start_tag();
}

std::string_view PullReader::name() {
  const std::size_t start = pos_;
  if (pos_ < document_.size() && is_name_start(document_[pos_])) {
    ++pos_;
    while (pos_ < document_.size() && is_name_char(document_[pos_])) {
      ++pos_;
    }
  }
  return document_.substr(start, pos_ - start);
}

void PullReader::skip_space() noexcept {
  while (pos_ < document_.size() && is_space(document_[pos_])) {
    ++pos_;
  }
}

diag::Status PullReader::attribute(Event& event) {
  const std::string_view key = name();
  if (key.empty()) {
    return fail(codes::kMalformed, "bad attribute in <" + event.name + ">");
  }
  skip_space();
  if (pos_ >= document_.size() || document_[pos_] != '=') {
    return fail(codes::kMalformed, "attribute " + std::string{key} + " has no value");
  }
  ++pos_;
  skip_space();
  const char quote = pos_ < document_.size() ? document_[pos_] : '\0';
  if (quote != '"' && quote != '\'') {
    return fail(codes::kMalformed, "attribute " + std::string{key} + " value is not quoted");
  }
  const std::size_t end = document_.find(quote, pos_ + 1);
  if (end == std::string_view::npos) {
    return fail(codes::kMalformed, "unterminated attribute value");
  }
  const std::string_view raw = document_.substr(pos_ + 1, end - pos_ - 1);
  if (raw.find('<') != std::string_view::npos) {
    return fail(codes::kMalformed, "'<' in attribute value");
  }
  auto value = decode(raw);
  if (!value.ok()) {
    return value.error();
  }
  pos_ = end + 1;
  event.attributes.emplace_back(std::string{key}, std::move(value).value());
  return diag::Done{};
}

diag::Outcome<Event> PullReader::start_tag() {
  ++pos_;  // '<'
  Event event;
  event.kind = EventKind::start_element;
  event.name = std::string{name()};
  if (event.name.empty()) {
    return fail(codes::kMalformed, "bad element name");
  }
  if (open_.empty() && seen_root_) {
    return fail(codes::kMalformed, "second root element <" + event.name + ">");
  }
  while (true) {
    const std::size_t before = pos_;
    skip_space();
    if (pos_ >= document_.size()) {
      return fail(codes::kMalformed, "unterminated start tag <" + event.name + ">");
    }
    const char c = document_[pos_];
    if (c == '>' || (c == '/' && document_.substr(pos_).starts_with("/>"))) {
      break;
    }
    if (pos_ == before) {
      return fail(codes::kMalformed, "missing space before an attribute in <" + event.name + ">");
    }
    if (auto s = attribute(event); !s.ok()) {
      return s.error();
    }
  }
  if (open_.size() >= limits_.max_depth) {
    return fail(codes::kDepth, "XML element nesting deeper than " + std::to_string(limits_.max_depth) + " levels");
  }
  seen_root_ = true;
  if (document_[pos_] == '/') {
    pos_ += 2;
    pending_end_ = event.name;
  } else {
    ++pos_;
    open_.push_back(event.name);
  }
  return event;
}

diag::Outcome<Event> PullReader::end_tag() {
  pos_ += 2;  // "</"
  Event event;
  event.kind = EventKind::end_element;
  event.name = std::string{name()};
  skip_space();
  if (pos_ >= document_.size() || document_[pos_] != '>') {
    return fail(codes::kMalformed, "bad end tag </" + event.name + ">");
  }
  ++pos_;
  if (open_.empty() || open_.back() != event.name) {
    return fail(codes::kMalformed, "end tag </" + event.name + "> does not match the open element");
  }
  open_.pop_back();
  return event;
}

diag::Outcome<Event> PullReader::cdata() {
  if (open_.empty()) {
    return fail(codes::kMalformed, "CDATA section outside the root element");
  }
  const std::size_t start = pos_ + 9;  // "<![CDATA["
  const std::size_t end = document_.find("]]>", start);
  if (end == std::string_view::npos) {
    return fail(codes::kMalformed, "unterminated CDATA section");
  }
  Event event;
  event.kind = EventKind::text;
  event.text = std::string{document_.substr(start, end - start)};
  pos_ = end + 3;
  return event;
}

// Character data up to the next '<'. Returns an event with empty text when
// the data is whitespace only (skipped).
diag::Outcome<Event> PullReader::character_data() {
  const std::size_t end = std::min(document_.find('<', pos_), document_.size());
  const std::string_view raw = document_.substr(pos_, end - pos_);
  Event event;
  event.kind = EventKind::text;
  if (all_space(raw)) {
    pos_ = end;
    return event;
  }
  if (open_.empty()) {
    return fail(codes::kMalformed, "text outside the root element");
  }
  auto text = decode(raw);
  if (!text.ok()) {
    return text.error();
  }
  pos_ = end;
  event.text = std::move(text).value();
  return event;
}

diag::Outcome<std::string> PullReader::decode(std::string_view raw) const {
  std::string out;
  out.reserve(raw.size());
  std::size_t i = 0;
  while (i < raw.size()) {
    const std::size_t amp = raw.find('&', i);
    out.append(raw.substr(i, std::min(amp, raw.size()) - i));
    if (amp == std::string_view::npos) {
      break;
    }
    const std::size_t semi = raw.find(';', amp);
    const std::string_view body = semi == std::string_view::npos ? raw.substr(amp + 1) : raw.substr(amp + 1, semi - amp - 1);
    if (semi == std::string_view::npos || body.size() > 10) {
      return diag::make(codes::kEntity, "unterminated entity reference '&" + std::string{body.substr(0, 10)} + "'");
    }
    if (const auto c = predefined_entity(body)) {
      out.push_back(*c);
    } else if (const auto cp = body.starts_with('#') ? character_reference(body) : std::nullopt) {
      append_utf8(out, *cp);
    } else {
      return diag::make(codes::kEntity, "entity '&" + std::string{body} +
                                            ";' is not one of the five predefined entities or a valid character reference");
    }
    i = semi + 1;
  }
  return out;
}

}  // namespace hefesto::tapeout::signoff::xml
