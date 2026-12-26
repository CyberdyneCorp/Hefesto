// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The small technology of the block tests (block_fixture.hpp) and of the
// iPadOS simulator probe (tests/ios/digital_probe.cpp): named sky130A, LEF
// layers metal1/metal2, GDS 68/20 and 69/20, labels on 68/5 and 68/16, 10 nm
// internal units, a 10 nm manufacturing grid. No test framework, so the
// probe can include it.
//
// Owner: BLOCK, IMPORT (core workstream).

#pragma once

#include <string_view>

namespace hefesto::digital::test {

inline constexpr std::string_view kBlockTech = R"(tech
  format 35
  sky130A
end
version
  version 1.0.471
end
planes
  active,a
  metal1,m1
  metal2,m2
end
types
  active polysilicon,poly
  metal1 metal1,m1
  metal2 metal2,m2
end
contact
end
styles
  styletype mos
  metal1 20
  metal2 21
end
compose
end
connect
  m1 m1
  m2 m2
end
cifoutput
style gds
  scalefactor 10 nanometers
  gridlimit 5
  layer M1 m1
  calma 68 20
  layer M2 m2
  calma 69 20
end
cifinput
style gds
  scalefactor 10 nanometers
  layer m1 M1
  labels M1
  calma M1 68 20
  layer m1 M1PIN
  labels M1PIN port
  calma M1PIN 68 16
  calma M1PIN 68 5
  layer m2 M2
  calma M2 69 20
end
drc
end
extract
end
)";

}  // namespace hefesto::digital::test
