// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Replay of the desktop golden transcripts (`"harness": "desk"`:
// tests/golden/AGENT/mcp/desk/MCP-DESK-01..10, safe/MCP-SAFE-11..14;
// m11-agent-mcp-server task 14.6, design D16) on the headless desktop test
// host (fake UI loop, fake approver, fake clock). Hand oracles only; nothing
// needs Magic. The format is hefesto.mcp-transcript/1 (tests/golden/AGENT/
// mcp/README.md) with the desk steps described in
// tools/golden/mcp_client/desk.py; the patterns are the README's subset:
// exact values, "$any", {"$type"}, {"$subset"} with {"$absent": true} and
// {"$optional": p}, {"$contains"}, {"$prefix"}, {"$in"}, {"$has"} (an array
// element matches) and {"$min"}.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "endpoint/desk_host.hpp"
#include "hefesto/mcp/safety/optin.hpp"

namespace mcp = hefesto::mcp;
namespace shell = hefesto::shell;
using Json = nlohmann::json;
using hefesto::mcp::test::DeskHost;
using hefesto::mcp::test::SocketClient;

namespace {

// ---- patterns -------------------------------------------------------------

bool matches(const Json& pattern, const Json& value, std::string& why);

bool type_is(const std::string& type, const Json& value) {
  static const std::map<std::string, std::function<bool(const Json&)>> kTypes = {
      {"string", [](const Json& v) { return v.is_string(); }},   {"object", [](const Json& v) { return v.is_object(); }},
      {"array", [](const Json& v) { return v.is_array(); }},     {"number", [](const Json& v) { return v.is_number(); }},
      {"boolean", [](const Json& v) { return v.is_boolean(); }}, {"null", [](const Json& v) { return v.is_null(); }}};
  const auto it = kTypes.find(type);
  return it != kTypes.end() && it->second(value);
}

bool subset(const Json& pattern, const Json& value, std::string& why) {
  if (!value.is_object()) {
    why = "not an object: " + value.dump();
    return false;
  }
  for (const auto& [key, member] : pattern.items()) {
    const bool present = value.contains(key);
    if (member.is_object() && member.contains("$absent")) {
      if (present) {
        why = "member " + key + " present";
        return false;
      }
      continue;
    }
    if (member.is_object() && member.contains("$optional")) {
      if (present && !matches(member["$optional"], value[key], why)) {
        return false;
      }
      continue;
    }
    if (!present) {
      why = "member " + key + " missing in " + value.dump();
      return false;
    }
    if (!matches(member, value[key], why)) {
      why = key + ": " + why;
      return false;
    }
  }
  return true;
}

bool contains(const Json& needle, const Json& value) {
  if (value.is_string() && needle.is_string()) {
    return value.get<std::string>().find(needle.get<std::string>()) != std::string::npos;
  }
  return value.is_array() && std::find(value.begin(), value.end(), needle) != value.end();
}

bool has_element(const Json& pattern, const Json& value) {
  if (!value.is_array()) {
    return false;
  }
  std::string ignored;
  return std::any_of(value.begin(), value.end(), [&](const Json& e) { return matches(pattern, e, ignored); });
}

bool in_list(const Json& list, const Json& value) {
  std::string ignored;
  return std::any_of(list.begin(), list.end(), [&](const Json& p) { return matches(p, value, ignored); });
}

// The {"$form": argument} patterns.
bool special(const std::string& form, const Json& argument, const Json& value, std::string& why) {
  bool ok = false;
  if (form == "$type") {
    ok = type_is(argument.get<std::string>(), value);
  } else if (form == "$subset") {
    return subset(argument, value, why);
  } else if (form == "$contains") {
    ok = contains(argument, value);
  } else if (form == "$prefix") {
    ok = value.is_string() && value.get<std::string>().starts_with(argument.get<std::string>());
  } else if (form == "$in") {
    ok = in_list(argument, value);
  } else if (form == "$has") {
    ok = has_element(argument, value);
  } else if (form == "$min") {
    ok = value.is_number() && value.get<double>() >= argument.get<double>();
  }
  if (!ok) {
    why = form + " " + argument.dump() + " does not match " + value.dump();
  }
  return ok;
}

bool matches(const Json& pattern, const Json& value, std::string& why) {
  if (pattern.is_string() && pattern == "$any") {
    return true;
  }
  if (pattern.is_object() && pattern.size() == 1 && pattern.begin().key().starts_with("$")) {
    return special(pattern.begin().key(), pattern.begin().value(), value, why);
  }
  if (pattern != value) {
    why = "expected " + pattern.dump() + ", got " + value.dump();
    return false;
  }
  return true;
}

// ---- the audit log under failure -------------------------------------------

// The audit log's file system: the session's, whose appends fail once
// `fail` is set (MCP-SAFE-11: a write failure after the start).
class SwitchableFileSystem final : public hefesto::platform::FileSystem {
 public:
  explicit SwitchableFileSystem(hefesto::platform::FileSystem& base) : base_(base) {}
  bool fail = false;
  hefesto::diag::Outcome<std::string> read(const hefesto::platform::Path& p) override { return base_.read(p); }
  hefesto::diag::Status write_atomic(const hefesto::platform::Path& p, std::string_view d) override {
    return fail ? refused() : base_.write_atomic(p, d);
  }
  hefesto::diag::Status append(const hefesto::platform::Path& p, std::string_view d) override {
    return fail ? refused() : base_.append(p, d);
  }
  bool exists(const hefesto::platform::Path& p) override { return base_.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const hefesto::platform::Path& p) override { return base_.size(p); }
  hefesto::diag::Outcome<std::vector<hefesto::platform::Path>> list(const hefesto::platform::Path& p) override {
    return base_.list(p);
  }
  hefesto::diag::Status create_directories(const hefesto::platform::Path& p) override {
    return base_.create_directories(p);
  }
  hefesto::diag::Status rename(const hefesto::platform::Path& a, const hefesto::platform::Path& b) override {
    return fail ? refused() : base_.rename(a, b);
  }
  hefesto::diag::Status remove(const hefesto::platform::Path& p) override { return base_.remove(p); }

 private:
  static hefesto::diag::Status refused() { return hefesto::diag::make("PLATFORM-IO-001", "disk full"); }
  hefesto::platform::FileSystem& base_;
};

// ---- the replay ---------------------------------------------------------------

std::vector<Json> read_lines(const std::filesystem::path& path) {
  std::ifstream in{path};
  std::vector<Json> lines;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty()) {
      lines.push_back(Json::parse(line));
    }
  }
  return lines;
}

std::string mode_text(const std::filesystem::path& path) {
  struct stat info {};
  if (::lstat(path.c_str(), &info) != 0) {
    return "missing";
  }
  std::array<char, 8> text{};
  const unsigned bits = info.st_mode & 0777U;
  std::snprintf(text.data(), text.size(), "%04o", bits);
  return text.data();
}

// The output of a shell command (the network listener check).
std::string command_output(const std::string& command) {
  std::string out;
  if (std::FILE* pipe = ::popen(command.c_str(), "r")) {
    std::array<char, 512> buffer{};
    while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
      out += buffer.data();
    }
    ::pclose(pipe);
  }
  return out;
}

// MCP-DESK-01: no TCP or UDP socket of this process, by lsof (macOS, most
// Linux images) or ss (iproute2). Empty when the check holds or no tool is
// installed (then the report says so).
std::string network_sockets() {
  const std::string pid = std::to_string(::getpid());
  if (!command_output("command -v lsof").empty()) {
    return command_output("lsof -nP -a -p " + pid + " -iTCP -iUDP 2>/dev/null | tail -n +2");
  }
  if (!command_output("command -v ss").empty()) {
    return command_output("ss -Htuanp 2>/dev/null | grep 'pid=" + pid + ",' || true");
  }
  return {};
}

class Replay {
 public:
  explicit Replay(const std::filesystem::path& path) {
    auto lines = read_lines(path);
    REQUIRE_FALSE(lines.empty());
    header_ = lines.front();
    steps_.assign(lines.begin() + 1, lines.end());
  }

  [[nodiscard]] const Json& header() const { return header_; }

  // The first failing step, or "" when every step held.
  std::string run() {
    setup(header_.value("setup", Json::object()));
    for (std::size_t i = 0; i < steps_.size(); ++i) {
      if (std::string why = step(steps_[i]); !why.empty()) {
        return "step " + std::to_string(i + 1) + " " + steps_[i].dump() + ": " + why;
      }
    }
    return {};
  }

 private:
  using Handler = std::string (Replay::*)(const Json& argument, const Json& step);

  void setup(const Json& s) {
    for (const auto& line : s.value("user", Json::array())) {
      host_.session().ok(line.get<std::string>());
    }
    audit_files_ = std::make_unique<SwitchableFileSystem>(host_.session().files());
    host_.options().audit_files = audit_files_.get();
    host_.options().audit_max_file = s.value("audit_max_file", std::uint64_t{0});
    std::set<mcp::tools::ToolClass> classes;
    for (const auto& name : s.value("classes", Json::array({"read"}))) {
      classes.insert(*mcp::safety::parse_class_list(name.get<std::string>())->begin());
    }
    steps_at_enable_ = host_.session().editor().undo.step_count();
    host_.enable(classes, s.value("approve_without_asking", false), s.value("scratch", false));
  }

  std::string step(const Json& s) {
    static const std::map<std::string, Handler> kSteps = {
        {"connect", &Replay::connect},       {"send", &Replay::send},
        {"expect", &Replay::expect},         {"expect_closed", &Replay::expect_closed},
        {"close", &Replay::close},           {"await_card", &Replay::await_card},
        {"cards", &Replay::cards},
        {"answer", &Replay::answer},         {"clock", &Replay::clock},
        {"state", &Replay::state},           {"event", &Replay::event},
        {"user", &Replay::user},             {"layout", &Replay::layout},
        {"undo", &Replay::undo},             {"apply_scratch", &Replay::apply_scratch},
        {"audit_fail", &Replay::audit_fail}, {"audit", &Replay::audit},
        {"property", &Replay::property},     {"file", &Replay::file},
        {"modes", &Replay::modes},           {"no_network_listener", &Replay::no_network_listener},
        {"disable", &Replay::disable}};
    // A desk action is written inside the README's harness-specific `stub`.
    const Json& action = s.contains("stub") ? s["stub"] : s;
    for (const auto& [key, handler] : kSteps) {
      if (action.contains(key)) {
        return (this->*handler)(action[key], s);
      }
    }
    return "unknown step";
  }

  SocketClient& client(const Json& s) { return *clients_.at(s.value("client", "a")); }

  std::string connect(const Json& a, const Json& s) {
    const std::string token = a.value("token", "right");
    std::optional<std::string> sent;
    if (token == "right") {
      sent = host_.token();
    } else if (token != "none") {
      sent = token;
    }
    clients_[s.value("client", "a")] = std::make_unique<SocketClient>(host_.socket(), sent);
    if (a.value("initialize", false)) {
      client(s).initialize(a.value("name", "claude-code"));
    }
    return {};
  }
  std::string send(const Json& a, const Json& s) {
    client(s).send(a);
    return {};
  }
  std::string expect(const Json& a, const Json& s) {
    while (auto m = client(s).next()) {
      if (m->value("method", "") == "notifications/message") {
        continue;  // the README's default `ignore`
      }
      std::string why;
      return matches(a, *m, why) ? std::string{} : why;
    }
    return "no message";
  }
  std::string expect_closed(const Json&, const Json& s) {
    if (!client(s).closed_by_peer()) {
      return "still open";
    }
    return client(s).pending_bytes().empty() ? std::string{} : "bytes before closing: " + client(s).pending_bytes();
  }
  std::string close(const Json&, const Json& s) {
    clients_.erase(s.value("client", "a"));
    return {};
  }
  // {"count": n, "card": pattern}: the n-th approval card was shown and
  // names what `card` says ({client, tool, class, arguments}).
  std::string await_card(const Json& a, const Json&) {
    if (!host_.approver().wait_asked(a.value("count", std::size_t{1}))) {
      return "no approval card";
    }
    const auto asked = host_.approver().asked().back();
    const Json card = {{"client", asked.client},
                       {"tool", asked.tool},
                       {"class", asked.cls == mcp::tools::ToolClass::run ? "run" : "edit"},
                       {"arguments", asked.arguments}};
    std::string why;
    return matches(a.value("card", Json("$any")), card, why) ? std::string{} : why;
  }
  // The number of approval cards shown so far.
  std::string cards(const Json& a, const Json&) {
    std::string why;
    return matches(a, Json(host_.approver().asked().size()), why) ? std::string{} : why;
  }
  std::string answer(const Json& a, const Json&) {
    const std::string d = a.get<std::string>();
    host_.approver().answer(d == "allow" ? mcp::Decision::allow : mcp::Decision::deny);
    return {};
  }
  std::string clock(const Json& a, const Json&) {
    host_.clock().advance(std::chrono::milliseconds{a.value("advance_ms", 0)});
    return {};
  }
  std::string state(const Json& a, const Json&) {
    for (int i = 0; i < 400; ++i) {
      const auto st = host_.endpoint().state();
      Json value = {{"enabled", st.enabled}, {"clients", st.clients.size()}, {"waiting_for_approval", st.waiting_for_approval}};
      Json names = Json::array();
      for (const auto& c : st.clients) {
        names.push_back(c.client);
      }
      value["client_names"] = names;
      std::string why;
      if (matches(a, value, why)) {
        return {};
      }
      if (i == 399) {
        return why;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    return {};
  }
  std::string event(const Json& a, const Json&) {
    static const std::map<shell::McpEndpointEvent::Kind, std::string> kKinds = {
        {shell::McpEndpointEvent::Kind::connected, "connected"},
        {shell::McpEndpointEvent::Kind::disconnected, "disconnected"},
        {shell::McpEndpointEvent::Kind::refused, "refused"},
        {shell::McpEndpointEvent::Kind::client_named, "client_named"},
        {shell::McpEndpointEvent::Kind::scratch_applied, "scratch_applied"}};
    for (int i = 0; i < 400; ++i) {
      for (const auto& e : host_.events()) {
        Json value = {{"kind", kKinds.at(e.kind)}, {"client", e.client}, {"code", e.diagnostic ? e.diagnostic->code : ""}};
        std::string ignored;
        if (matches(a, value, ignored)) {
          return {};
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    return "no such event";
  }
  // A user command, typed between agent calls (the fake UI loop is paused).
  std::string user(const Json& a, const Json&) {
    host_.pause(true);
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    const bool ok = host_.session().run(a.get<std::string>()).ok();
    host_.pause(false);
    return ok ? std::string{} : "the user command failed";
  }
  std::string layout(const Json& a, const Json&) {
    std::string why;
    return matches(a, host_.session().layout(), why) ? std::string{} : why;
  }
  // {"label": ..., "added": n}: the newest done step and the steps added
  // since the endpoint started.
  std::string undo(const Json& a, const Json&) {
    const auto& log = host_.session().editor().undo;
    Json value = {{"added", static_cast<std::int64_t>(log.step_count()) - static_cast<std::int64_t>(steps_at_enable_)},
                  {"label", log.position() == 0 ? std::string{} : log.step_label(log.position() - 1)}};
    std::string why;
    return matches(Json{{"$subset", a}}, value, why) ? std::string{} : why;
  }
  std::string apply_scratch(const Json& a, const Json& s) {
    host_.pause(true);
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    const auto clients = host_.endpoint().state().clients;
    const std::string name = s.value("client_name", "claude-code");
    std::uint64_t id = 0;
    for (const auto& c : clients) {
      id = c.client == name ? c.connection : id;
    }
    auto applied = host_.endpoint().apply_scratch(id);
    host_.pause(false);
    if (!applied.ok()) {
      return applied.error().text;
    }
    std::string why;
    return matches(a, Json(applied.value()), why) ? std::string{} : why;
  }
  std::string audit_fail(const Json& a, const Json&) {
    audit_files_->fail = a.get<bool>();
    return {};
  }
  // {"record": pattern} some audit line matches; {"files": pattern} the
  // number of audit files.
  std::string audit(const Json& a, const Json&) {
    auto& fs = host_.session().files();
    const auto listed = fs.list("/work/.hefesto/mcp/audit");
    if (!listed.ok()) {
      return "no audit folder";
    }
    std::vector<Json> records;
    for (const auto& file : listed.value()) {
      std::istringstream text{fs.read(file).value()};
      for (std::string line; std::getline(text, line);) {
        records.push_back(Json::parse(line));
      }
    }
    std::string why;
    if (a.contains("files") && !matches(a["files"], Json(listed.value().size()), why)) {
      return "audit files: " + why;
    }
    if (a.contains("record") && !has_element(a["record"], Json(records))) {
      return "no audit record matches " + a["record"].dump();
    }
    return {};
  }
  std::string property(const Json& a, const Json&) {
    const auto* def = host_.session().editor().cells.find(a.at("cell").get<std::string>());
    if (def == nullptr) {
      return "no cell";
    }
    const auto* value = def->properties().find(a.at("name").get<std::string>());
    Json text = value == nullptr ? Json(nullptr) : Json(std::get<std::string>(*value));
    std::string why;
    return matches(a.at("value"), text, why) ? std::string{} : why;
  }
  // {"path": p, "exists": b} or {"under": dir, "name": n, "exists": b}.
  std::string file(const Json& a, const Json&) {
    auto& fs = host_.session().files();
    bool found = false;
    if (a.contains("path")) {
      found = fs.exists(a["path"].get<std::string>());
    } else {
      found = find_under(fs, a.at("under").get<std::string>(), a.at("name").get<std::string>());
    }
    return found == a.value("exists", true) ? std::string{} : "file presence differs; files: " + all_files(fs, "/");
  }
  static std::string all_files(hefesto::platform::FileSystem& fs, const hefesto::platform::Path& dir) {
    std::string out;
    const auto listed = fs.list(dir);
    for (const auto& p : listed.ok() ? listed.value() : std::vector<hefesto::platform::Path>{}) {
      const auto below = all_files(fs, p);
      out += below.empty() ? p.generic_string() + " " : below;
    }
    return out;
  }
  static bool find_under(hefesto::platform::FileSystem& fs, const hefesto::platform::Path& dir, const std::string& name) {
    const auto listed = fs.list(dir);
    if (!listed.ok()) {
      return false;
    }
    return std::any_of(listed.value().begin(), listed.value().end(), [&](const hefesto::platform::Path& p) {
      return p.filename() == name || find_under(fs, p, name);
    });
  }
  std::string modes(const Json& a, const Json&) {
    const auto st = host_.endpoint().state();
    Json value = {{"socket", mode_text(st.socket)},
                  {"dir", mode_text(st.socket.parent_path())},
                  {"descriptor", mode_text(st.descriptor)}};
    std::string why;
    return matches(a, value, why) ? std::string{} : why;
  }
  std::string no_network_listener(const Json&, const Json&) {
    const std::string sockets = network_sockets();
    return sockets.empty() ? std::string{} : "network sockets: " + sockets;
  }
  std::string disable(const Json&, const Json&) {
    host_.endpoint().disable();
    return {};
  }

  Json header_;
  std::vector<Json> steps_;
  // Declared before the host: the endpoint writes its exit record through it.
  std::unique_ptr<SwitchableFileSystem> audit_files_;
  DeskHost host_;
  std::map<std::string, std::unique_ptr<SocketClient>> clients_;
  std::size_t steps_at_enable_ = 0;
};

std::vector<std::filesystem::path> desk_transcripts() {
  const std::filesystem::path root{HEFESTO_GOLDEN_MCP_DIR};
  std::vector<std::filesystem::path> out;
  for (const char* family : {"desk", "safe"}) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(root / family, ec)) {
      const auto lines = read_lines(entry.path());
      if (entry.path().extension() == ".jsonl" && !lines.empty() && lines.front().value("harness", "") == "desk") {
        out.push_back(entry.path());
      }
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

TEST_CASE("desktop golden transcripts replay (MCP-DESK-01..10, MCP-SAFE-11..14)",
          "[cap:agent-mcp-server][req:Desktop endpoint][req:Desktop approval and activity]"
          "[req:Scratch-session isolation][req:Audit log and provenance][req:No network access and no model calls]") {
  const auto cases = desk_transcripts();
  REQUIRE(cases.size() == 14);
  for (const auto& path : cases) {
    DYNAMIC_SECTION(path.stem().string()) {
      Replay replay{path};
      CHECK(replay.header().value("format", "") == "hefesto.mcp-transcript/1");
      const std::string failure = replay.run();
      INFO(path.stem().string() << ": " << replay.header().value("title", "") << "\n" << failure);
      CHECK(failure.empty());
    }
  }
}

TEST_CASE("the desk replay's patterns", "[cap:agent-mcp-server][req:Desktop endpoint]") {
  std::string why;
  CHECK(matches("$any", Json{{"x", 1}}, why));
  CHECK(matches(Json{{"$subset", {{"a", 1}, {"b", {{"$absent", true}}}}}}, Json{{"a", 1}, {"c", 2}}, why));
  CHECK_FALSE(matches(Json{{"$subset", {{"b", {{"$absent", true}}}}}}, Json{{"b", 1}}, why));
  CHECK(matches(Json{{"$subset", {{"b", {{"$optional", 2}}}}}}, Json::object(), why));
  CHECK(matches(Json{{"$has", {{"$subset", {{"code", "X"}}}}}}, Json::array({{{"code", "Y"}}, {{"code", "X"}}}), why));
  CHECK(matches(Json{{"$prefix", "v1:"}}, "v1:client", why));
  CHECK(matches(Json{{"$contains", "metal1"}}, "cell top\nrect metal1", why));
  CHECK(matches(Json{{"$min", 2}}, 3, why));
  CHECK_FALSE(matches(Json{{"$in", {1, 2}}}, 3, why));
  CHECK(matches(Json{{"$type", "string"}}, "s", why));
}
