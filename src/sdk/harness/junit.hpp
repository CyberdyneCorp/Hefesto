// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `--junit <file>` (task 16.2): JUnit XML as CI services read it, one
// <testsuite> named after the plugin and one <testcase> per test file:
//
//   <testsuites name="hefesto-plugin-test" tests failures errors time>
//     <testsuite name="<id>@<version>" tests failures errors skipped time timestamp hostname>
//       <testcase classname="<id>" name="<test file>" time assertions>
//         <failure message type="assertion">every failed assertion, one per line</failure>
//         <error message type="session">a test file that did not run to its end</error>
//         <system-out>the session's output, for a failed file</system-out>
//
// tests/sdk/harness/junit.xsd is the schema the CTest checks it against.
//
// Owner: HARNESS.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "results.hpp"

namespace hefesto::plugin_test {

struct SuiteInfo {
  std::string name;        // <id>@<version>
  std::string classname;   // <id>
  std::string timestamp;   // ISO 8601, UTC, no zone suffix (the JUnit schema's type)
  std::string hostname;
};

[[nodiscard]] std::string junit_xml(const SuiteInfo& suite, const std::vector<FileResult>& results);

/// XML character data / attribute value; characters XML 1.0 cannot hold
/// become U+FFFD.
[[nodiscard]] std::string xml_escape(std::string_view text);

}  // namespace hefesto::plugin_test
