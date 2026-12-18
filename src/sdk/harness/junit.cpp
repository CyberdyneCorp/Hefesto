// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// JUnit XML writer. Owner: HARNESS.

#include "junit.hpp"

#include <cstdio>
#include <sstream>

namespace hefesto::plugin_test {
namespace {

std::string seconds(double s) {
  char text[32] = {};
  std::snprintf(text, sizeof text, "%.3f", s);
  return text;
}

std::string failure_text(const FileResult& r) {
  std::string text;
  for (const auto& f : r.failures) {
    text += f.where + ": " + f.message + "\n";
  }
  return text;
}

void write_case(std::ostringstream& out, const SuiteInfo& suite, const FileResult& r) {
  out << "    <testcase classname=\"" << xml_escape(suite.classname) << "\" name=\""
      << xml_escape(r.file.filename().string()) << "\" time=\"" << seconds(r.seconds) << "\" assertions=\""
      << r.assertions << "\"";
  if (r.passed()) {
    out << "/>\n";
    return;
  }
  out << ">\n";
  if (!r.failures.empty()) {
    const std::string first = r.failures.front().where + ": " + r.failures.front().message;
    out << "      <failure message=\"" << xml_escape(first) << "\" type=\"assertion\">" << xml_escape(failure_text(r))
        << "</failure>\n";
  }
  if (!r.completed) {
    out << "      <error message=\"the test file did not run to its end (exit status " << r.exit_status
        << ")\" type=\"session\"/>\n";
  }
  out << "      <system-out>" << xml_escape(r.console) << "</system-out>\n";
  out << "    </testcase>\n";
}

// Characters XML 1.0 can hold, by their first byte (UTF-8 is passed through).
bool xml_char(unsigned char c) { return c >= 0x20 || c == '\t' || c == '\n' || c == '\r'; }

}  // namespace

std::string xml_escape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    switch (ch) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      default:
        out += xml_char(static_cast<unsigned char>(ch)) ? std::string(1, ch) : std::string{"\xEF\xBF\xBD"};
    }
  }
  return out;
}

std::string junit_xml(const SuiteInfo& suite, const std::vector<FileResult>& results) {
  std::size_t failures = 0;
  std::size_t errors = 0;
  double total = 0.0;
  for (const auto& r : results) {
    failures += r.failures.empty() ? 0U : 1U;
    errors += r.completed ? 0U : 1U;
    total += r.seconds;
  }
  std::ostringstream out;
  out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  out << "<testsuites name=\"hefesto-plugin-test\" tests=\"" << results.size() << "\" failures=\"" << failures
      << "\" errors=\"" << errors << "\" time=\"" << seconds(total) << "\">\n";
  out << "  <testsuite name=\"" << xml_escape(suite.name) << "\" tests=\"" << results.size() << "\" failures=\""
      << failures << "\" errors=\"" << errors << "\" skipped=\"0\" time=\"" << seconds(total) << "\" timestamp=\""
      << xml_escape(suite.timestamp) << "\" hostname=\"" << xml_escape(suite.hostname) << "\">\n";
  for (const auto& r : results) {
    write_case(out, suite, r);
  }
  out << "  </testsuite>\n</testsuites>\n";
  return out.str();
}

}  // namespace hefesto::plugin_test
