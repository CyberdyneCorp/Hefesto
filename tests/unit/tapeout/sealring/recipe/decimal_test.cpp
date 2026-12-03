// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// parse_decimal (Q-TAPEOUT-41: a finite decimal, at most 6 fractional digits
// and 32 characters; TAPEOUT-SEALRING-003 otherwise) and Decimal's exact
// conversion to double (Python's float() of the same text).
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <string>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;

namespace {

std::string reason(std::string_view text) {
  const auto parsed = sr::parse_decimal(text);
  REQUIRE_FALSE(parsed.ok());
  CHECK(parsed.error().code == "TAPEOUT-SEALRING-003");
  return parsed.error().text;
}

}  // namespace

TEST_CASE("sizes are finite decimals with at most 6 fractional digits", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  CHECK(sr::parse_decimal("1000").value().micro == 1'000'000'000);
  CHECK(sr::parse_decimal("1000.0049").value().micro == 1'000'004'900);
  CHECK(sr::parse_decimal("0.000001").value().micro == 1);
  CHECK(sr::parse_decimal("+12.5").value().micro == 12'500'000);
  CHECK(sr::parse_decimal("-12.5").value().micro == -12'500'000);
  CHECK(sr::parse_decimal("1000.").value().micro == 1'000'000'000);
  CHECK(sr::parse_decimal(".5").value().micro == 500'000);
  CHECK(sr::parse_decimal("000000000000000000000000001.5").value().micro == 1'500'000);

  CHECK(reason("1000.0000001") == "invalid size \"1000.0000001\": more than 6 fractional digits");
  CHECK(reason(std::string(33, '1')) == "invalid size \"" + std::string(33, '1') + "\": more than 32 characters");
  for (const std::string_view bad : {"inf", "-inf", "nan", "NaN", "infinity", "1e3", "1E3", "1.5e-3", "0x10", " 1",
                                     "1 ", "", ".", "-", "1,5", "1.2.3", "12um"}) {
    INFO(bad);
    CHECK(reason(bad).ends_with("not a finite decimal number"));
  }
}

TEST_CASE("a number too long to hold is over the input limits", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  // Regression: more than 9 integer digits used to fail with 003 "too large"
  // while 123456789 failed with 040; both are over the 50 000 µm limit.
  const auto side = sr::parse_decimal("1234567890");
  REQUIRE_FALSE(side.ok());
  CHECK(side.error().code == "TAPEOUT-SEALRING-040");
  CHECK(side.error().text == "die side 1234567890 µm exceeds the 50 000 µm limit");
  const auto separation = sr::parse_decimal("99999999999", sr::Quantity::separation);
  REQUIRE_FALSE(separation.ok());
  CHECK(separation.error().code == "TAPEOUT-SEALRING-040");
  CHECK(separation.error().text == "separation 99999999999 µm is outside 0..1000 µm");
  CHECK(sr::parse_decimal("-99999999999", sr::Quantity::separation).error().code == "TAPEOUT-SEALRING-040");
  CHECK(reason("-1234567890") == "invalid size \"-1234567890\": must be positive");
  // Nine digits still parse; validate() applies the limit.
  CHECK(sr::parse_decimal("999999999.999999").value().micro == 999'999'999'999'999);
}

TEST_CASE("a decimal converts to double as Python's float() does", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  for (const std::string_view text : {"1000", "1000.0049", "8695.8", "0.1", "49987.999999", "2920.005", "0.000001"}) {
    INFO(text);
    const auto parsed = sr::parse_decimal(text);
    REQUIRE(parsed.ok());
    // strtod is correctly rounded, as Python's float().
    CHECK(parsed.value().to_double() == std::strtod(std::string{text}.c_str(), nullptr));
    CHECK(sr::Decimal{parsed.value().micro}.to_string() == (text == "1000" ? "1000" : std::string{text}));
  }
  CHECK(sr::Decimal{-12'500'000}.to_string() == "-12.5");
  CHECK(sr::Decimal::nanometers(10700).to_string() == "10.7");
}
