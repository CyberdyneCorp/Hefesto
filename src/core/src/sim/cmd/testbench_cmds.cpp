// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Testbench options of `sim` (simulation-command "Subcommand table"):
// testbench, dut, bind, source, extra, pdk, corner, analysis, save, option
// and deck. Each edit goes through Call::edit (saved at once, one undo step,
// nothing changed on failure).
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "hefesto/cmd/prompt.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/tech/technology.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

const diag::Status kDone = diag::Done{};

std::string join(const Args& args, std::size_t first) {
  std::string out;
  for (std::size_t i = first; i < args.size(); ++i) {
    out += (out.empty() ? "" : " ") + args[i];
  }
  return out;
}

bool same_name(std::string_view a, std::string_view b) {
  return ascii_lower(a) == ascii_lower(b);
}

diag::Diagnostic value_error(std::string text) {
  return diag::make(cmd_codes::kValue, std::move(text));
}

// --- testbench ---

Result testbench_new(Call& call, const std::string& name) {
  if (!is_safe_testbench_name(name)) {
    return Call::fail(cmd_codes::kTestbench, "sim testbench: bad testbench name \"" + name + "\"");
  }
  std::vector<Testbench> next = call.session.testbenches;
  // A name that differs from an existing one only in letter case would
  // share its folder on a case-insensitive file system (macOS, iPadOS).
  const auto taken =
      std::find_if(next.begin(), next.end(), [&](const Testbench& t) { return same_name(t.name, name); });
  if (taken != next.end()) {
    return Call::fail(cmd_codes::kTestbench, "sim testbench: testbench " + taken->name + " exists");
  }
  for (Testbench& t : next) {
    TestbenchExtras e = extras_of(t);
    e.current = false;
    t.extras = std::make_shared<const TestbenchExtras>(std::move(e));
  }
  Testbench tb;
  tb.name = name;
  tb.dut.kind = CircuitSource::Kind::spice;
  if (call.editor.technology) {
    tb.pdk = call.editor.technology->name();
  }
  TestbenchExtras extras;
  extras.current = true;
  tb.extras = std::make_shared<const TestbenchExtras>(std::move(extras));
  next.push_back(std::move(tb));
  if (auto r = call.replace_all(std::move(next), {name}); !r.ok()) {
    return r;
  }
  call.jobs().prestart();  // Q-SIM-31: the worker starts while the testbench is set up
  return Result::success(cmd::Value{name});
}

std::size_t find_testbench(const std::vector<Testbench>& tbs, const std::string& name) {
  const auto it = std::find_if(tbs.begin(), tbs.end(), [&](const Testbench& t) { return t.name == name; });
  return static_cast<std::size_t>(it - tbs.begin());
}

Result testbench_select(Call& call, const std::string& name) {
  std::vector<Testbench> next = call.session.testbenches;
  const std::size_t i = find_testbench(next, name);
  if (i >= next.size()) {
    return Call::fail(cmd_codes::kTestbench, "sim testbench: no testbench " + name);
  }
  for (std::size_t k = 0; k < next.size(); ++k) {
    TestbenchExtras e = extras_of(next[k]);
    e.current = k == i;
    next[k].extras = std::make_shared<const TestbenchExtras>(std::move(e));
  }
  Result selected = call.replace_all(std::move(next), {});
  if (selected.ok()) {
    call.jobs().prestart();  // Q-SIM-31
  }
  return selected;
}

Result testbench_delete(Call& call, const std::string& name) {
  std::vector<Testbench> next = call.session.testbenches;
  const std::size_t i = find_testbench(next, name);
  if (i >= next.size()) {
    return Call::fail(cmd_codes::kTestbench, "sim testbench: no testbench " + name);
  }
  // "after confirmation in interactive use": a question nobody can answer
  // (headless, scripts) goes ahead.
  if (call.editor.prompt != nullptr &&
      cmd::try_confirm(call.editor.prompt, "Delete testbench " + name + " and its stored jobs?") == false) {
    return Result::success();
  }
  const bool was_current = extras_of(next[i]).current;
  next.erase(next.begin() + static_cast<std::ptrdiff_t>(i));
  if (was_current && !next.empty()) {
    TestbenchExtras e = extras_of(next.front());
    e.current = true;
    next.front().extras = std::make_shared<const TestbenchExtras>(std::move(e));
  }
  auto& stored = call.session.stored_jobs;
  stored.erase(std::remove_if(stored.begin(), stored.end(),
                              [&](const JobId& id) {
                                const JobRecord* rec = call.session.jobs.record(id);
                                return rec != nullptr && rec->options.testbench == name;
                              }),
               stored.end());
  return call.replace_all(std::move(next), {}, name);
}

// --- dut ---

std::string dut_text(const Testbench& tb) {
  constexpr std::array<const char*, 3> kModes{"none", "c", "rc"};
  switch (tb.dut.kind) {
    case CircuitSource::Kind::layout:
      return "layout " + tb.dut.name + " -parasitics " + kModes[static_cast<std::size_t>(tb.dut.parasitics)];
    case CircuitSource::Kind::schematic: return "schematic " + tb.dut.name;
    case CircuitSource::Kind::spice: return tb.dut.name.empty() ? std::string{} : "netlist " + tb.dut.name + " " + tb.subckt;
    case CircuitSource::Kind::raw: return "none " + tb.dut.name;
  }
  return {};
}

Result dut_layout(Call& call) {
  const auto opts = parse_options(call.args, 2, {"parasitics", "cthresh"}, {"reuse"});
  if (!opts || opts->positional.size() != 0) {
    return call.usage();
  }
  ParasiticMode mode = ParasiticMode::none;
  if (const std::string* p = opts->get("parasitics")) {
    const auto k = Call::keyword(*p, {"none", "c", "rc"});
    if (!k) {
      return Call::fail(value_error("sim dut: bad parasitics \"" + *p + "\" (none, c or rc)"));
    }
    mode = static_cast<ParasiticMode>(*k);
  }
  std::optional<double> cthresh;
  if (const std::string* c = opts->get("cthresh")) {
    auto v = parse_sim_number(*c);
    if (!v.ok()) {
      return Call::fail(v.error());
    }
    cthresh = v.value();
  }
  const std::string cell = call.args[1];
  const bool reuse = opts->has("reuse");
  return call.edit([&](Testbench& tb, TestbenchExtras& e) {
    tb.dut = CircuitSource{CircuitSource::Kind::layout, cell, mode};
    tb.subckt = cell;
    e.layout = LayoutDutOptions{cthresh, reuse};
    return kDone;
  });
}

Result dut_file(Call& call, CircuitSource::Kind kind, std::size_t words) {
  if (call.args.size() != words + 1) {
    return call.usage();
  }
  const std::string file = call.args[1];
  const std::string subckt = words == 2 ? call.args[2] : std::string{};
  return call.edit([&](Testbench& tb, TestbenchExtras&) {
    tb.dut = CircuitSource{kind, file, ParasiticMode::none};
    tb.subckt = subckt;
    return kDone;
  });
}

// --- source ---

std::optional<Stimulus::Kind> stimulus_kind(std::string_view word) {
  const auto k = Call::keyword(word, {"dc", "pulse", "sin", "pwl"});
  return k ? std::optional<Stimulus::Kind>{static_cast<Stimulus::Kind>(*k)} : std::nullopt;
}

/// Reads the numbers after the kind and the optional `ac <mag> [<phase>]`.
diag::Status read_stimulus_values(const std::vector<std::string>& words, Stimulus& s) {
  std::size_t i = 0;
  for (; i < words.size() && !same_name(words[i], "ac"); ++i) {
    auto v = parse_sim_number(words[i]);
    if (!v.ok()) {
      return v.error();
    }
    s.values.push_back(v.value());
  }
  if (i == words.size()) {
    return kDone;
  }
  if (i + 1 >= words.size() || i + 3 < words.size()) {
    return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("source")});
  }
  auto mag = parse_sim_number(words[i + 1]);
  if (!mag.ok()) {
    return mag.error();
  }
  s.ac_magnitude = mag.value();
  if (i + 2 < words.size()) {
    auto phase = parse_sim_number(words[i + 2]);
    if (!phase.ok()) {
      return phase.error();
    }
    s.ac_phase = phase.value();
  }
  return kDone;
}

Result source_define(Call& call) {
  const auto opts = parse_options(call.args, 0, {}, {"supply"});
  if (!opts || opts->positional.size() < 4) {
    return call.usage();
  }
  const auto& w = opts->positional;
  const auto kind = stimulus_kind(w[3]);
  if (!kind) {
    return Call::fail(value_error("sim source: bad kind \"" + w[3] + "\" (dc, pulse, sin or pwl)"));
  }
  Stimulus s{w[0], w[1], w[2], *kind, {}, std::nullopt, std::nullopt};
  if (auto status = read_stimulus_values({w.begin() + 4, w.end()}, s); !status.ok()) {
    return Call::fail(status.error());
  }
  if (auto line = stimulus_line(s); !line.ok()) {
    return Call::fail(line.error());
  }
  const bool supply = opts->has("supply");
  return call.edit([&](Testbench& tb, TestbenchExtras& e) {
    auto& list = tb.stimuli;
    const auto it = std::find_if(list.begin(), list.end(), [&](const Stimulus& x) { return same_name(x.name, s.name); });
    if (it != list.end()) {
      std::erase(e.supplies, it->name);
      *it = s;
    } else {
      list.push_back(s);
    }
    if (supply) {
      e.supplies.push_back(s.name);
    }
    return kDone;
  });
}

// --- analysis ---

diag::Outcome<double> number_at(const Args& args, std::size_t i) {
  if (i >= args.size()) {
    return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
  }
  return parse_sim_number(args[i]);
}

diag::Status read_numbers(const Args& args, std::size_t first, std::initializer_list<double*> out) {
  std::size_t i = first;
  for (double* target : out) {
    auto v = number_at(args, i++);
    if (!v.ok()) {
      return v.error();
    }
    *target = v.value();
  }
  return kDone;
}

diag::Status read_sweep(const Args& args, std::size_t first, Analysis& a) {
  if (first + 3 >= args.size()) {
    return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
  }
  a.sweep = ascii_lower(args[first]);
  double points = 0.0;
  if (auto status = read_numbers(args, first + 1, {&points, &a.fstart, &a.fstop}); !status.ok()) {
    return status;
  }
  a.points = static_cast<std::int64_t>(points);
  if (static_cast<double>(a.points) != points) {
    return diag::make(cmd_codes::kValue, "sim analysis: points must be an integer");
  }
  return kDone;
}

diag::Status read_dc(const Args& args, Analysis& a) {
  a.sweep1.source = args.size() > 2 ? args[2] : std::string{};
  if (auto s = read_numbers(args, 3, {&a.sweep1.start, &a.sweep1.stop, &a.sweep1.step}); !s.ok()) {
    return s;
  }
  if (args.size() == 6) {
    return kDone;
  }
  DcSweep second;
  second.source = args.size() > 6 ? args[6] : std::string{};
  if (auto s = read_numbers(args, 7, {&second.start, &second.stop, &second.step}); !s.ok()) {
    return s;
  }
  a.sweep2 = second;
  return args.size() == 10 ? kDone : diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
}

diag::Status read_tran(const Args& args, Analysis& a) {
  Args words = args;
  if (!words.empty() && same_name(words.back(), "uic")) {
    a.uic = true;
    words.pop_back();
  }
  if (auto s = read_numbers(words, 2, {&a.tstep, &a.tstop}); !s.ok()) {
    return s;
  }
  double extra = 0.0;
  for (std::size_t i = 4; i < words.size() && i < 6; ++i) {
    if (auto s = read_numbers(words, i, {&extra}); !s.ok()) {
      return s;
    }
    (i == 4 ? a.tstart : a.tmax) = extra;
  }
  return words.size() <= 6 ? kDone : diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
}

/// `v(<out>[,<ref>])` of a noise analysis.
diag::Status read_noise(const Args& args, Analysis& a) {
  if (args.size() < 4) {
    return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
  }
  std::string out = args[2];
  if (out.size() > 3 && same_name(out.substr(0, 2), "v(") && out.back() == ')') {
    out = out.substr(2, out.size() - 3);
  }
  const auto comma = out.find(',');
  a.output = out.substr(0, comma);
  a.reference = comma == std::string::npos ? std::string{} : out.substr(comma + 1);
  a.input = args[3];
  return read_sweep(args, 4, a);
}

diag::Outcome<Analysis> read_analysis(const Args& args) {
  const auto kind = args.size() > 1 ? Call::keyword(args[1], {"op", "dc", "ac", "tran", "noise", "tf"}) : std::nullopt;
  if (!kind) {
    return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax("analysis")});
  }
  Analysis a;
  a.kind = static_cast<Analysis::Kind>(*kind);
  diag::Status status = kDone;
  switch (a.kind) {
    case Analysis::Kind::op: break;
    case Analysis::Kind::dc: status = read_dc(args, a); break;
    case Analysis::Kind::ac: status = read_sweep(args, 2, a); break;
    case Analysis::Kind::tran: status = read_tran(args, a); break;
    case Analysis::Kind::noise: status = read_noise(args, a); break;
    case Analysis::Kind::tf:
      a.output = args.size() > 2 ? args[2] : std::string{};
      a.input = args.size() > 3 ? args[3] : std::string{};
      break;
  }
  if (!status.ok()) {
    return status.error();
  }
  return a;
}

std::vector<std::string> source_names(const Testbench& tb) {
  std::vector<std::string> names;
  for (const Stimulus& s : tb.stimuli) {
    names.push_back(s.name);
  }
  return names;
}

// --- corner ---

/// SIM-RUNSET-007 for the first section the PDK's corner table does not
/// have (no table: every section is accepted).
diag::Status check_sections(const std::optional<CornerTable>& table, const std::vector<std::string>& sections) {
  if (!table) {
    return kDone;
  }
  for (const std::string& c : sections) {
    if (table->corner(c) == nullptr) {
      return diag::make("SIM-RUNSET-007", "sim corner: unknown corner " + c);
    }
  }
  return kDone;
}

Result corner_sweep(Call& call) {
  const auto opts = parse_options(call.args, 1, {"temp", "supply"}, {});
  if (!opts || opts->positional.size() != 1 || opts->get("temp") == nullptr) {
    return call.usage();
  }
  auto sections = split_list(opts->positional[0]);
  auto temps = parse_sim_list(*opts->get("temp"));
  auto supplies = opts->get("supply") ? parse_sim_list(*opts->get("supply")) : diag::Outcome<std::vector<double>>{std::vector<double>{1.0}};
  if (!sections.ok() || !temps.ok() || !supplies.ok()) {
    return Call::fail(!sections.ok() ? sections.error() : !temps.ok() ? temps.error() : supplies.error());
  }
  return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
    if (auto known = check_sections(corner_table(tb), sections.value()); !known.ok()) {
      return known;
    }
    auto& sets = e.user_corners.sets;
    std::erase_if(sets, [](const CornerSetDefinition& s) { return s.name == kSweepCornerSet; });
    sets.push_back(CornerSetDefinition{std::string{kSweepCornerSet}, sections.value(), temps.value(),
                                       supplies.value(), {}});
    e.corner_set = std::string{kSweepCornerSet};
    return kDone;
  });
}

}  // namespace

std::optional<CornerTable> corner_table(const Testbench& tb) {
  auto table = bundled_corner_table(tb.pdk);
  if (!table.ok()) {
    return std::nullopt;
  }
  std::vector<diag::Diagnostic> warnings;
  auto merged = merge_user_corners(table.value(), extras_of(tb).user_corners, warnings);
  return merged.ok() ? std::optional<CornerTable>{std::move(merged.value())} : std::nullopt;
}

diag::Outcome<std::vector<std::string>> analysis_cards(const Testbench& tb) {
  std::vector<std::string> cards;
  const auto sources = source_names(tb);
  for (const Analysis& a : extras_of(tb).analyses) {
    auto card = analysis_card(a, sources);
    if (!card.ok()) {
      return card.error();
    }
    cards.push_back(std::move(card.value()));
  }
  return cards;
}

diag::Outcome<Testbench> compose_testbench(const Testbench& tb, platform::FileSystem& files) {
  Testbench out = tb;
  const TestbenchExtras& extras = extras_of(tb);
  if (tb.dut.kind == CircuitSource::Kind::raw) {
    auto text = files.read(tb.dut.name);
    if (!text.ok()) {
      return diag::make("SIM-DECK-001", "cannot read deck " + tb.dut.name + ": " + text.error().text);
    }
    out.lines.clear();
    std::string line;
    for (const char c : text.value()) {
      if (c == '\n') {
        out.lines.push_back(std::move(line));
        line.clear();
      } else if (c != '\r') {
        line += c;
      }
    }
    if (!line.empty()) {
      out.lines.push_back(std::move(line));
    }
    return out;
  }
  auto cards = analysis_cards(tb);
  if (!cards.ok()) {
    return cards.error();
  }
  out.lines = std::move(cards.value());
  if (extras.save == SaveMode::all || extras.save == SaveMode::all_currents) {
    out.saves = {"all"};
  }
  if (extras.save == SaveMode::all_currents) {
    out.options.emplace_back("savecurrents");
  }
  return out;
}

Result testbench_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    const Testbench* tb = call.current();
    return Result::success(cmd::Value{tb != nullptr ? tb->name : std::string{}});
  }
  const auto k = Call::keyword(a[0], {"new", "select", "delete", "list"});
  if (k == 3 && a.size() == 1) {
    std::vector<std::string> names;
    for (const Testbench& tb : call.session.testbenches) {
      names.push_back(tb.name);
    }
    return Result::success(list_value(names));
  }
  if (!k || *k == 3 || a.size() != 2) {
    return call.usage();
  }
  switch (*k) {
    case 0: return testbench_new(call, a[1]);
    case 1: return testbench_select(call, a[1]);
    default: return testbench_delete(call, a[1]);
  }
}

Result dut_cmd(Call& call) {
  if (call.args.empty()) {
    auto tb = call.require_testbench();
    return tb.ok() ? Result::success(cmd::Value{dut_text(*tb.value())}) : Call::fail(tb.error());
  }
  const auto k = Call::keyword(call.args[0], {"layout", "netlist", "schematic", "none"});
  if (!k || call.args.size() < 2) {
    return call.usage();
  }
  switch (*k) {
    case 0: return dut_layout(call);
    case 1: return dut_file(call, CircuitSource::Kind::spice, 2);
    case 2: return dut_file(call, CircuitSource::Kind::schematic, 1);
    default: return dut_file(call, CircuitSource::Kind::raw, 1);
  }
}

Result bind_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const auto& bindings = tb.value()->bindings;
  if (call.args.empty()) {
    cmd::Value::List all;
    for (const PortBinding& b : bindings) {
      all.emplace_back(cmd::Value::List{cmd::Value{b.port}, cmd::Value{b.node}});
    }
    return Result::success(cmd::Value{std::move(all)});
  }
  const std::string port = call.args[0];
  if (call.args.size() == 1) {
    const auto it = std::find_if(bindings.begin(), bindings.end(), [&](const PortBinding& b) { return b.port == port; });
    return it != bindings.end() ? Result::success(cmd::Value{it->node})
                                : Call::fail(value_error("sim bind: port " + port + " is not bound"));
  }
  if (call.args.size() != 2) {
    return call.usage();
  }
  const std::string node = call.args[1];
  return call.edit([&](Testbench& t, TestbenchExtras&) {
    auto it = std::find_if(t.bindings.begin(), t.bindings.end(), [&](const PortBinding& b) { return b.port == port; });
    if (it != t.bindings.end()) {
      it->node = node;
    } else {
      t.bindings.push_back(PortBinding{port, node});
    }
    return kDone;
  });
}

Result source_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    return call.usage();
  }
  if (a.size() == 1 && same_name(a[0], "list")) {
    auto tb = call.require_testbench();
    if (!tb.ok()) {
      return Call::fail(tb.error());
    }
    std::vector<std::string> lines;
    for (const Stimulus& s : tb.value()->stimuli) {
      auto line = stimulus_line(s);
      lines.push_back(line.ok() ? line.value() : s.name);
    }
    return Result::success(list_value(lines));
  }
  if (a.size() == 2 && same_name(a[0], "delete")) {
    const std::string name = a[1];
    return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
      const auto n = std::erase_if(tb.stimuli, [&](const Stimulus& s) { return same_name(s.name, name); });
      std::erase_if(e.supplies, [&](const std::string& s) { return same_name(s, name); });
      return n != 0 ? kDone : value_error("sim source: no source " + name);
    });
  }
  return source_define(call);
}

Result extra_cmd(Call& call) {
  const Args& a = call.args;
  const auto k = a.empty() ? std::nullopt : Call::keyword(a[0], {"add", "clear", "list"});
  if (!k || (*k == 0 && a.size() < 2) || (*k != 0 && a.size() != 1)) {
    return call.usage();
  }
  if (*k == 2) {
    auto tb = call.require_testbench();
    return tb.ok() ? Result::success(list_value(tb.value()->extra_lines)) : Call::fail(tb.error());
  }
  const std::string line = join(a, 1);
  return call.edit([&](Testbench& tb, TestbenchExtras&) {
    if (*k == 0) {
      tb.extra_lines.push_back(line);
    } else {
      tb.extra_lines.clear();
    }
    return kDone;
  });
}

Result pdk_cmd(Call& call) {
  if (call.args.empty()) {
    auto tb = call.require_testbench();
    return tb.ok() ? Result::success(cmd::Value{tb.value()->pdk}) : Call::fail(tb.error());
  }
  if (call.args.size() != 1) {
    return call.usage();
  }
  const std::string pdk = call.args[0];
  return call.edit([&](Testbench& tb, TestbenchExtras&) {
    tb.pdk = pdk;
    return kDone;
  });
}

Result corner_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const Args& a = call.args;
  if (a.empty()) {
    return Result::success(cmd::Value{tb.value()->corner});
  }
  if (same_name(a[0], "list") && a.size() == 1) {
    std::vector<std::string> names;
    if (const auto table = corner_table(*tb.value())) {
      for (const CornerDefinition& c : table->corners) {
        names.push_back(c.name);
      }
    }
    return Result::success(list_value(names));
  }
  if (same_name(a[0], "sweep")) {
    return corner_sweep(call);
  }
  if (a.size() != 1) {
    return call.usage();
  }
  const std::string name = a[0];
  return call.edit([&](Testbench& t, TestbenchExtras&) -> diag::Status {
    const auto table = corner_table(t);
    if (table && table->corner(name) == nullptr) {
      return diag::make("SIM-RUNSET-007", "sim corner: unknown corner " + name);
    }
    t.corner = name;
    return kDone;
  });
}

Result analysis_cmd(Call& call) {
  const Args& a = call.args;
  const auto k = a.empty() ? std::nullopt : Call::keyword(a[0], {"add", "clear", "list"});
  if (!k || (*k != 0 && a.size() != 1)) {
    return call.usage();
  }
  if (*k == 2) {
    auto tb = call.require_testbench();
    if (!tb.ok()) {
      return Call::fail(tb.error());
    }
    auto cards = analysis_cards(*tb.value());
    return cards.ok() ? Result::success(list_value(cards.value())) : Call::fail(cards.error());
  }
  if (*k == 1) {
    return call.edit([](Testbench&, TestbenchExtras& e) {
      e.analyses.clear();
      return kDone;
    });
  }
  auto analysis = read_analysis(a);
  if (!analysis.ok()) {
    return Call::fail(analysis.error());
  }
  return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
    if (auto card = analysis_card(analysis.value(), source_names(tb)); !card.ok()) {
      return card.error();
    }
    e.analyses.push_back(analysis.value());
    return kDone;
  });
}

Result save_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    return call.usage();
  }
  std::optional<SaveMode> mode;
  if (a.size() == 1) {
    for (const auto& [word, m] : {std::pair{"default", SaveMode::defaults}, std::pair{"all", SaveMode::all},
                                  std::pair{"all+currents", SaveMode::all_currents}}) {
      if (same_name(a[0], word)) {
        mode = m;
      }
    }
  }
  const Args vectors = mode ? Args{} : a;
  return call.edit([&](Testbench& tb, TestbenchExtras& e) {
    e.save = mode.value_or(SaveMode::vectors);
    tb.saves = vectors;
    return kDone;
  });
}

Result option_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    return call.usage();
  }
  const bool clear = a.size() == 1 && same_name(a[0], "clear");
  const std::string text = join(a, 0);
  return call.edit([&](Testbench& tb, TestbenchExtras&) {
    if (clear) {
      tb.options.clear();
    } else {
      tb.options.push_back(text);
    }
    return kDone;
  });
}

Result deck_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const Args& a = call.args;
  if (!a.empty() && (a.size() != 2 || !same_name(a[0], "write"))) {
    return call.usage();
  }
  auto deck = call.prepare_deck(*tb.value());
  if (!deck.ok()) {
    return Call::fail(deck.error());
  }
  if (a.empty()) {
    return Result::success(list_value(deck.value().lines));
  }
  std::string text;
  for (const std::string& line : deck.value().lines) {
    text += line + "\n";
  }
  if (auto status = call.ctx.services().files.write_atomic(a[1], text); !status.ok()) {
    return Call::fail(cmd_codes::kStore, "sim deck: cannot write " + a[1] + ": " + status.error().text);
  }
  return Result::success();
}

}  // namespace hefesto::sim::cmdimpl
