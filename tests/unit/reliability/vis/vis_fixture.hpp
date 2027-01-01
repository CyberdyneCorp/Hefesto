// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Stored runs written by hand for the view tests (openspec/changes/
// m10-reliability section 10).
//
// Owner: VIS.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/reliability/vis/run_files.hpp"

namespace hefesto::test::relvis {

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
using json = nlohmann::json;

inline constexpr const char* kNodes = "net,node,x_um,y_um,layer,drop_V,time_s\n";
inline constexpr const char* kDevices = "net,device,node,drop_V,budget_V,violation\n";
inline constexpr const char* kGeometry = "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b\n";
inline constexpr const char* kEm =
    "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,width_um,cuts,direction,metric,value_mA,limit_mA,ratio,status,rule_id,"
    "temperature_C,source\n";

struct Runs {
  platform::MemoryFileSystem files;

  void write(const std::string& path, const std::string& text) {
    (void)files.create_directories(platform::Path{path}.parent_path());
    REQUIRE(files.write_atomic(path, text).ok());
  }

  static json record(const std::string& id, const std::string& kind) {
    return json{{"id", id},
                {"kind", kind},
                {"cell", "core"},
                {"staleness", {{"cells", json::array()}, {"extractStyle", "s"}, {"job", ""}, {"jobDigest", ""},
                               {"rulesSha256", ""}, {"setupSha256", ""}}}};
  }

  /// Writes and loads an EM run of `core`.
  rel::RunData em(const std::string& rows, const std::string& geometry, const std::string& id = "20261106-100000-core-em",
                  const json& extra = json::object()) {
    json doc = record(id, "em");
    doc.update(extra, true);
    const std::string folder = "/p/reliability/" + id + "/";
    write(folder + "run.json", doc.dump());
    write(folder + "em-items.csv", kEm + rows);
    write(folder + "geometry.csv", kGeometry + geometry);
    return load(folder);
  }

  rel::RunData ir(const std::string& nodes, const std::string& devices, const std::string& geometry,
                  const json& extra = json::object()) {
    const std::string id = "20261106-090000-core-irdrop";
    json doc = record(id, "irdrop");
    doc.update(extra, true);
    const std::string folder = "/p/reliability/" + id + "/";
    write(folder + "run.json", doc.dump());
    write(folder + "irdrop-nodes.csv", kNodes + nodes);
    write(folder + "irdrop-devices.csv", kDevices + devices);
    write(folder + "geometry.csv", kGeometry + geometry);
    return load(folder);
  }

  rel::RunData load(const std::string& folder) {
    auto stored = rel::read_run(files, folder.substr(0, folder.size() - 1));
    REQUIRE(stored.ok());
    diag::CollectingSink sink;
    auto data = rel::load_run_data(files, std::move(stored).value(), sink);
    if (!data.ok()) {
      FAIL(data.error().code + " " + data.error().text);
    }
    return std::move(data).value();
  }
};

/// VDD: two failing joined metal1 wires, a separate warning wire, a failing
/// via and a passing and an unchecked wire; GND: one failing wire.
inline std::string em_rows() {
  return "VDD,R3,cut,via1,20.0000,5.0000,20.2000,5.2000,,1,down,avg,3.750000e-01,3.000000e-01,1.250000e+00,fail,"
         "JMAXVIA1,105.0,cosim\n"
         "VDD,R1,wire,metal1,10.0000,5.0000,11.0000,5.4000,0.4000,,x,avg,1.200000e+00,1.000000e+00,1.200000e+00,fail,"
         "JMAXM1,105.0,cosim\n"
         "GND,R1,wire,metal1,0.0000,0.0000,4.0000,1.0000,1.0000,,x,avg,2.200000e+00,2.000000e+00,1.100000e+00,fail,"
         "JMAXM1,105.0,cosim\n"
         "VDD,R2,wire,metal1,11.0000,5.0000,12.0000,5.4000,0.4000,,x,avg,1.050000e+00,1.000000e+00,1.050000e+00,fail,"
         "JMAXM1,105.0,cosim\n"
         "VDD,R4,wire,metal2,30.0000,5.0000,40.0000,6.0000,1.0000,,x,rms,1.800000e+00,2.000000e+00,9.000000e-01,warn,"
         "JRMSM2,105.0,cosim\n"
         "VDD,R4,wire,metal2,30.0000,5.0000,40.0000,6.0000,1.0000,,x,avg,2.000000e-01,2.000000e+00,1.000000e-01,pass,"
         "JMAXM2,105.0,cosim\n"
         "VDD,R5,wire,metal2,40.0000,5.0000,50.0000,6.0000,1.0000,,x,avg,2.000000e-01,2.000000e+00,1.000000e-01,pass,"
         "JMAXM2,105.0,cosim\n"
         "VDD,R6,wire,poly,50.0000,5.0000,60.0000,6.0000,1.0000,,x,-,,,,unchecked,no-rule,,cosim\n";
}

inline std::string em_geometry() {
  return "GND,R1,wire,metal1,0.0000,0.0000,4.0000,1.0000,GND,GND.n1\n"
         "VDD,R1,wire,metal1,10.0000,5.0000,11.0000,5.4000,VDD.n1,VDD.n2\n"
         "VDD,R2,wire,metal1,11.0000,5.0000,12.0000,5.4000,VDD.n2,VDD.n3\n"
         "VDD,R3,cut,via1,20.0000,5.0000,20.2000,5.2000,VDD.n3,VDD.n4\n"
         "VDD,R4,wire,metal2,30.0000,5.0000,40.0000,6.0000,VDD.n4,VDD.n5\n"
         "VDD,R5,wire,metal2,40.0000,5.0000,50.0000,6.0000,VDD.n5,VDD.n6\n"
         "VDD,R6,wire,poly,50.0000,5.0000,60.0000,6.0000,VDD.n6,VDD.n7\n";
}

/// The split wire of "Wire split between its two nodes" and node VDD.n12.
inline std::string ir_nodes() {
  return "VDD,VDD.n1,0.0000,1.0000,metal1,1.000000e-02,1.000000e-09\n"
         "VDD,VDD.n2,10.0000,1.0000,metal1,1.400000e-02,2.000000e-09\n"
         "VDD,VDD.n12,30.0000,1.0000,metal1,2.300000e-02,4.200000e-09\n";
}

inline std::string ir_devices() {
  return "VDD,M1000,VDD.n12,2.300000e-02,2.000000e-02,1\n"
         "VDD,M1001,VDD.n1,1.000000e-02,2.000000e-02,0\n";
}

inline std::string ir_geometry() {
  return "VDD,R1,wire,metal1,0.0000,0.0000,10.0000,2.0000,VDD.n1,VDD.n2\n"
         "VDD,R2,wire,metal1,10.0000,0.0000,30.0000,2.0000,VDD.n2,VDD.n12\n";
}

inline json dynamic_run() {
  return json{{"mode", "dynamic"},
              {"window", {0.0, 1e-8}},
              {"supplies", json::array({json{{"net", "VDD"}, {"budgetV", 0.02}}})},
              {"staleness", {{"job", "j7"}}}};
}

}  // namespace hefesto::test::relvis
