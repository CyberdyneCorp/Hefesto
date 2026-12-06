// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The XML pull reader (openspec/changes/m13-tapeout-signoff tasks.md 8.1;
// design D9, Q-TAPEOUT-63): one test per construct and per refusal. Every
// requirement is native: the reader reads no magic-compat setting.
//
// Owner: LAYERS.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"

namespace xml = hefesto::tapeout::signoff::xml;

namespace {

struct Read {
  std::vector<xml::Event> events;
  std::string error;  // code of the refusal, empty when the document was read
};

Read read_all(std::string_view text, xml::XmlLimits limits = {}) {
  Read out;
  xml::PullReader reader{text, limits};
  for (int guard = 0; guard < 100000; ++guard) {
    auto event = reader.next();
    if (!event.ok()) {
      out.error = event.error().code;
      return out;
    }
    if (event.value().kind == xml::EventKind::end_document) {
      return out;
    }
    out.events.push_back(event.value());
  }
  out.error = "loop";
  return out;
}

std::string nested(std::size_t depth) {
  std::string text;
  for (std::size_t i = 0; i < depth; ++i) {
    text += "<a>";
  }
  for (std::size_t i = 0; i < depth; ++i) {
    text += "</a>";
  }
  return text;
}

}  // namespace

TEST_CASE("the XML reader gives elements, attributes and decoded text",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  const auto r = read_all(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!-- c -->\n<root k='a&amp;b' n=\"&#65;&#x42;\">"
      "x &lt;y&gt; &quot;z&apos; <![CDATA[<raw>&amp;]]><e/></root>");
  REQUIRE(r.error.empty());
  REQUIRE(r.events.size() == 6);
  CHECK(r.events[0].kind == xml::EventKind::start_element);
  CHECK(r.events[0].name == "root");
  REQUIRE(r.events[0].attributes.size() == 2);
  CHECK(r.events[0].attributes[0] == std::pair<std::string, std::string>{"k", "a&b"});
  CHECK(r.events[0].attributes[1].second == "AB");
  CHECK(r.events[1].text == "x <y> \"z' ");
  CHECK(r.events[2].text == "<raw>&amp;");
  CHECK(r.events[3].name == "e");
  CHECK(r.events[4].kind == xml::EventKind::end_element);
  CHECK(r.events[4].name == "e");
  CHECK(r.events[5].name == "root");
}

TEST_CASE("Entity expansion in a report", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // A billion-laughs DTD is refused at <!DOCTYPE, before any entity is read.
  const auto r = read_all(
      "<?xml version=\"1.0\"?><!DOCTYPE lolz [<!ENTITY lol \"lol\"><!ENTITY lol2 \"&lol;&lol;&lol;\">]>"
      "<report-database>&lol2;</report-database>");
  CHECK(r.error == "TAPEOUT-SIGNOFF-201");
  CHECK(r.events.empty());
}

TEST_CASE("the XML reader takes depth 64 and refuses depth 65", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(read_all(nested(64)).error.empty());
  CHECK(read_all(nested(65)).error == "TAPEOUT-SIGNOFF-202");
  CHECK(read_all(nested(3), xml::XmlLimits{2}).error == "TAPEOUT-SIGNOFF-202");
}

TEST_CASE("the XML reader refuses each malformed construct", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(read_all("<a>\xC3(</a>").error == "TAPEOUT-SIGNOFF-203");      // invalid UTF-8
  CHECK(read_all("<a>\xED\xA0\x80</a>").error == "TAPEOUT-SIGNOFF-203");  // surrogate
  CHECK(read_all("<a>&nbsp;</a>").error == "TAPEOUT-SIGNOFF-204");
  CHECK(read_all("<a>&#0;</a>").error == "TAPEOUT-SIGNOFF-204");
  CHECK(read_all("<a>&#x110000;</a>").error == "TAPEOUT-SIGNOFF-204");
  CHECK(read_all("<a>&amp</a>").error == "TAPEOUT-SIGNOFF-204");
  CHECK(read_all("<a></b>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a/><b/>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("text<a/>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a k=v/>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a k='<'/>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a><!-- open</a>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<a><![CDATA[x</a>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("<!ELEMENT a ANY><a/>").error == "TAPEOUT-SIGNOFF-200");
  CHECK(read_all("").error == "TAPEOUT-SIGNOFF-200");
}

TEST_CASE("an XML reader error repeats on every later call", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  xml::PullReader reader{"<a></b>"};
  REQUIRE(reader.next().ok());
  const auto first = reader.next();
  REQUIRE_FALSE(first.ok());
  const auto again = reader.next();
  REQUIRE_FALSE(again.ok());
  CHECK(again.error().code == first.error().code);
}

TEST_CASE("is_valid_utf8 accepts well-formed text only", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(xml::is_valid_utf8("plain \xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80"));
  CHECK_FALSE(xml::is_valid_utf8("\xC0\x80"));          // overlong
  CHECK_FALSE(xml::is_valid_utf8("\xE0\x80\x80"));      // overlong
  CHECK_FALSE(xml::is_valid_utf8("\xF4\x90\x80\x80"));  // above U+10FFFF
  CHECK_FALSE(xml::is_valid_utf8("\xE2\x82"));          // truncated
}
