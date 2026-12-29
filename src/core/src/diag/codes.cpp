// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/diag/codes.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "diag/area_codes.hpp"

namespace hefesto::diag {

namespace {

using enum Severity;

// Keep sorted by code. Never renumber or reuse a code once released.
constexpr std::array kTable = {
    CodeInfo{"CLI-LOG-001", warning, "The session log file cannot be opened; the run continues without it."},
    CodeInfo{"CLI-SCRIPT-001", error, "A script file named on the command line cannot be read."},
    CodeInfo{"CLI-TECH-001", warning, "Retired in M1, never reused. Was: `-T <tech>` recorded but not loaded; `-T` now loads the technology at startup."},
    CodeInfo{"CLI-USAGE-001", error, "Invalid command-line option or option argument."},
    CodeInfo{"CMD-DISPATCH-001", error, "Unknown command name; the command was not run."},
    CodeInfo{"CMD-INTERNAL-001", error, "A command handler raised an unexpected internal error; the command failed."},
    CodeInfo{"CMD-PARSE-001", error, "Retired in M4, never reused. Was: command script has an unterminated double quote (M0 command-script reader; lines are Tcl now)."},
    CodeInfo{"CMD-PARSE-002", error, "Retired in M4, never reused. Was: command script has an unterminated brace group (M0 command-script reader; lines are Tcl now)."},
    CodeInfo{"CMD-PARSE-003", error, "Retired in M4, never reused. Was: extra characters after a closing quote or brace in a command script (M0 command-script reader; lines are Tcl now)."},
    CodeInfo{"CMD-REGISTRY-001", error, "A command with the same name is already registered."},
    CodeInfo{"CMD-SESSION-001", error, "The command needs an editor session (technology, cells, windows) and none is attached."},
    CodeInfo{"CMD-USAGE-001", error, "Wrong number or form of command arguments."},
    CodeInfo{"CORE-NOTIMPL-001", error, "Retired in M1, never reused. Was: a declared feature not implemented yet (M1 scaffolding stub)."},
    CodeInfo{"CORE-NOTIMPL-002", error, "Retired in M2, never reused. Was: not implemented yet (an M2 command or function registered by the M2 scaffold before its workstream landed it)."},
    CodeInfo{"CORE-NOTIMPL-003", error, "Retired in M3, never reused. Was: not implemented yet (a `drc` option or M3 function stubbed by the M3 scaffold before its workstream landed it)."},
    CodeInfo{"CORE-NOTIMPL-004", error, "Retired in M4, never reused. Was: not implemented yet (an M4 command or function registered by the M4 scaffold before its workstream landed it)."},
    CodeInfo{"CORE-NOTIMPL-005", error, "Retired in M5, never reused. Was: an M5 command option or function declared by the M5 scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-006", error, "Retired in M6, never reused. Was: an M6 command option or function declared by the M6 scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-007", error, "Not implemented yet: an M8 schematic function declared by the M8 scaffold before its workstream landed it (retired at M8 exit)."},
    CodeInfo{"CORE-NOTIMPL-008", error, "Retired in M7, never reused. Was: an M7 extraction or netlisting command option or function declared by the M7 scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-009", error, "Retired in M9, never reused. Was: an M9 LVS or simulation command or function declared by the M9 scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-010", error, "Retired in M10, never reused. Was: an M10 plotting or maze-routing command or function declared by the M10 plot/route scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-011", error, "Not implemented yet: an M13 tapeout command or function declared before its workstream landed it (fill, seal ring, sign-off or shuttle export; retired at M13 exit)."},
    CodeInfo{"CORE-NOTIMPL-012", error, "Retired in M10, never reused. Was: an M10 digital-flow command or function (block import, placement, flow runs, results, macro export) declared by the scaffold before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-013", error, "Retired in M11, never reused. Was: an M11 MCP server function declared before its workstream landed it."},
    CodeInfo{"CORE-NOTIMPL-014", error, "Not implemented yet: an M13 plugin host function or command declared before its workstream landed it (retired at the m13-plugins exit)."},
    CodeInfo{"CORE-NOTIMPL-015", error, "Not implemented yet: an M12 plowing command option or function declared before its workstream landed it (retired at the m12-plowing exit)."},
    CodeInfo{"CORE-NOTIMPL-016", error, "Not implemented yet: an M10 collaboration function (merge, git, sync) declared by the m10-diff-collab scaffold before its workstream landed it (retired at the change's exit)."},
    CodeInfo{"CORE-NOTIMPL-017", error, "Not implemented yet: an M10 reliability (EM/IR) command or function declared by the m10-reliability scaffold before its workstream landed it (retired at the change's exit)."},
    CodeInfo{"PLATFORM-IO-001", error, "A file cannot be read."},
    CodeInfo{"PLATFORM-IO-002", error, "A file cannot be written."},
    CodeInfo{"PLATFORM-IO-003", error, "A directory cannot be created, listed or removed."},
    CodeInfo{"PLATFORM-IO-004", error, "A file or directory does not exist."},
    CodeInfo{"PLATFORM-LOG-001", warning, "The session log cannot be opened; the session continues without it."},
    CodeInfo{"PLATFORM-PDK-001", error, "A technology was not found in any PDK or technology root."},
    CodeInfo{"PLATFORM-PROCESS-001", error, "An external process could not be started or waited for."},
    CodeInfo{"PLATFORM-UNSUPPORTED-001", error, "The requested platform service is not available on this platform."},
    CodeInfo{"PLATFORM-WORKER-001", error, "A frame for a worker channel is empty or larger than the channel's frame limit; it was not sent."},
    CodeInfo{"PLATFORM-WORKER-002", error, "A worker channel is closed (the worker exited or was terminated); the frame was not sent."},
    CodeInfo{"SETTINGS-FILE-001", error, "A project settings file is malformed."},
    CodeInfo{"SETTINGS-NAME-001", error, "Unknown project setting name."},
    CodeInfo{"SETTINGS-VALUE-001", error, "Invalid value for a project setting."},
};

constexpr bool is_upper_alnum(char c) noexcept {
  return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

constexpr bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

// True when `part` is non-empty and made of upper-case letters and digits.
constexpr bool is_word(std::string_view part) noexcept {
  return !part.empty() && std::all_of(part.begin(), part.end(), is_upper_alnum);
}

const std::array<CodeArea, 44>& areas() noexcept {
  static const std::array<CodeArea, 44> table = {
      CodeArea{"core", "", "docs/diagnostics/codes.md", kTable},
      CodeArea{"tech", "TECH", "docs/diagnostics/codes/tech.md", area_codes::tech()},
      CodeArea{"db", "DB", "docs/diagnostics/codes/db.md", area_codes::db()},
      CodeArea{"cell", "CELL", "docs/diagnostics/codes/cell.md", area_codes::cell()},
      CodeArea{"display", "DISPLAY", "docs/diagnostics/codes/display.md", area_codes::display()},
      CodeArea{"view", "VIEW", "docs/diagnostics/codes/view.md", area_codes::view()},
      CodeArea{"pdk", "PDK", "docs/diagnostics/codes/pdk.md", area_codes::pdk()},
      CodeArea{"app", "APP", "docs/diagnostics/codes/app.md", area_codes::app()},
      CodeArea{"undo", "UNDO", "docs/diagnostics/codes/undo.md", area_codes::undo()},
      CodeArea{"select", "SELECT", "docs/diagnostics/codes/select.md", area_codes::select()},
      CodeArea{"connect", "CONNECT", "docs/diagnostics/codes/connect.md", area_codes::connect()},
      CodeArea{"ui", "UI", "docs/diagnostics/codes/ui.md", area_codes::ui()},
      CodeArea{"wiring", "WIRE", "docs/diagnostics/codes/wire.md", area_codes::wiring()},
      // M3 areas (openspec/changes/m3-drc/design.md D1).
      CodeArea{"drc", "DRC", "docs/diagnostics/codes/drc.md", area_codes::drc()},
      CodeArea{"hints", "HINTS", "docs/diagnostics/codes/hints.md", area_codes::hints()},
      // M4 areas (openspec/changes/m4-scripting/design.md D1).
      CodeArea{"script", "SCRIPT", "docs/diagnostics/codes/script.md", area_codes::script()},
      CodeArea{"pcell", "PCELL", "docs/diagnostics/codes/pcell.md", area_codes::pcell()},
      CodeArea{"tools", "TOOLS", "docs/diagnostics/codes/tools.md", area_codes::tools()},
      CodeArea{"gui", "GUI", "docs/diagnostics/codes/gui.md", area_codes::gui()},
      // M5 areas (openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D1).
      CodeArea{"mask", "MASK", "docs/diagnostics/codes/mask.md", area_codes::mask()},
      CodeArea{"gds", "GDS", "docs/diagnostics/codes/gds.md", area_codes::gds()},
      CodeArea{"cif", "CIF", "docs/diagnostics/codes/cif.md", area_codes::cif()},
      // M6 areas (openspec/changes/archive/2026-11-22-m6-lef-def-oasis/design.md D1).
      CodeArea{"lef", "LEF", "docs/diagnostics/codes/lef.md", area_codes::lef()},
      CodeArea{"def", "DEF", "docs/diagnostics/codes/def.md", area_codes::def()},
      CodeArea{"oasis", "OASIS", "docs/diagnostics/codes/oasis.md", area_codes::oasis()},
      CodeArea{"extflat", "EXTFLAT", "docs/diagnostics/codes/extflat.md", area_codes::extflat()},
      CodeArea{"extract", "EXTRACT", "docs/diagnostics/codes/extract.md", area_codes::extract()},
      // M8 area (openspec/changes/m8-schematic/design.md D3).
      CodeArea{"schem", "SCHEM", "docs/diagnostics/codes/schem.md", area_codes::schem()},
      // M10 area (openspec/changes/m10-3d-view/design.md D2).
      CodeArea{"view3d", "VIEW3D", "docs/diagnostics/codes/view3d.md", area_codes::view3d()},
      // M7 areas (openspec/changes/m7-extraction/design.md D2).
      CodeArea{"netlist", "NETLIST", "docs/diagnostics/codes/netlist.md", area_codes::netlist()},
      CodeArea{"extresist", "EXTRESIST", "docs/diagnostics/codes/extresist.md", area_codes::extresist()},
      CodeArea{"antenna", "ANTENNA", "docs/diagnostics/codes/antenna.md", area_codes::antenna()},
      // M9 areas (openspec/changes/m9-lvs-simulation/design.md D3).
      CodeArea{"lvs", "LVS", "docs/diagnostics/codes/lvs.md", area_codes::lvs()},
      CodeArea{"sim", "SIM", "docs/diagnostics/codes/sim.md", area_codes::sim()},
      // M10 plot/route areas (openspec/changes/m10-plot-route/design.md D3).
      CodeArea{"plot", "PLOT", "docs/diagnostics/codes/plot.md", area_codes::plot()},
      CodeArea{"route", "ROUTE", "docs/diagnostics/codes/route.md", area_codes::route()},
      // M13 tapeout area (openspec/changes/m13-tapeout-shuttle/design.md D3).
      CodeArea{"tapeout", "TAPEOUT", "docs/diagnostics/codes/tapeout.md", area_codes::tapeout()},
      // M10 digital flow (openspec/changes/m10-digital-flow/design.md D3).
      CodeArea{"digital", "DIGITAL", "docs/diagnostics/codes/digital.md", area_codes::digital()},
      // M11 MCP server area (openspec/changes/m11-agent-mcp-server/design.md D3).
      CodeArea{"mcp", "MCP", "docs/diagnostics/codes/mcp.md", area_codes::mcp()},
      // M13 operations area (openspec/changes/m13-operations/design.md D3).
      CodeArea{"ops", "OPS", "docs/diagnostics/codes/ops.md", area_codes::ops()},
      // M13 plugin area (openspec/changes/m13-plugins/design.md D3).
      CodeArea{"plugin", "PLUGIN", "docs/diagnostics/codes/plugin.md", area_codes::plugin()},
      // M10 reliability area (openspec/changes/m10-reliability/design.md D3, D17).
      CodeArea{"reliability", "REL", "docs/diagnostics/codes/reliability.md", area_codes::reliability()},
      // M12 plow area (openspec/changes/m12-plowing/design.md D3).
      CodeArea{"plow", "PLOW", "docs/diagnostics/codes/plow.md", area_codes::plow()},
      // M10 collaboration and diff area (openspec/changes/m10-diff-collab/design.md D3).
      CodeArea{"collab", "COLLAB", "docs/diagnostics/codes/collab.md", area_codes::collab()},
  };
  return table;
}

// Every code of every area, sorted by code (built once).
const std::vector<CodeInfo>& merged() {
  static const std::vector<CodeInfo> all = [] {
    std::vector<CodeInfo> codes;
    for (const auto& area : areas()) {
      codes.insert(codes.end(), area.codes.begin(), area.codes.end());
    }
    std::sort(codes.begin(), codes.end(), [](const CodeInfo& a, const CodeInfo& b) { return a.code < b.code; });
    return codes;
  }();
  return all;
}

std::string render_rows(std::span<const CodeInfo> codes) {
  std::string out = "| Code | Default severity | Meaning |\n|---|---|---|\n";
  for (const auto& info : codes) {
    out += "| `";
    out += info.code;
    out += "` | ";
    out += severity_name(info.severity);
    out += " | ";
    out += info.summary;
    out += " |\n";
  }
  return out;
}

}  // namespace

std::span<const CodeInfo> code_table() noexcept {
  return merged();
}

std::span<const CodeArea> code_areas() noexcept {
  return areas();
}

std::optional<CodeArea> find_code_area(std::string_view name) noexcept {
  for (const auto& area : areas()) {
    if (area.name == name) {
      return area;
    }
  }
  return std::nullopt;
}

std::optional<CodeInfo> find_code(std::string_view code) noexcept {
  const auto& table = merged();
  const auto it = std::lower_bound(table.begin(), table.end(), code,
                                    [](const CodeInfo& info, std::string_view c) { return info.code < c; });
  if (it == table.end() || it->code != code) {
    return std::nullopt;
  }
  return *it;
}

bool is_well_formed_code(std::string_view code) noexcept {
  const auto first = code.find('-');
  const auto last = code.rfind('-');
  if (first == std::string_view::npos || first == last) {
    return false;
  }
  const auto number = code.substr(last + 1);
  return is_word(code.substr(0, first)) && is_word(code.substr(first + 1, last - first - 1)) &&
         number.size() == 3 && std::all_of(number.begin(), number.end(), is_digit);
}

std::string render_code_table_markdown() {
  return render_rows(kTable);
}

std::string render_code_table_markdown(std::string_view area) {
  const auto found = find_code_area(area);
  return render_rows(found ? found->codes : std::span<const CodeInfo>{});
}

}  // namespace hefesto::diag
