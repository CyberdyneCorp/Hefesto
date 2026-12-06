// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for plugin command schemas and command lines
// (capability plugin-api, requirements "Plugin command arguments and
// results", "Plugin input limits"; Q-PLUGIN-12, -13, -16; m13-plugins
// design D14, task 8.5).
//
// Input: the first line is a schema, one argument per blank-separated
// token `name:type[!][=default]` (type int, double, string, bool, coord,
// layer, cell or enum(a|b|...); `!` marks it required); the second line is
// the magic-compat flag (`0` or anything else); the rest is a command line,
// split like a typed line. The arguments are parsed against a fixed session
// (a small technology, two cells). Nothing may crash, leak or hang, every
// refusal is PLUGIN-CMD-002, and an accepted call's canonical log line must
// parse back to the same values (the log replays the call).
//
// Owner: CMD (openspec/changes/m13-plugins design D3).

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/descriptor.hpp"
#include "hefesto/plugin/bridge/result.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace {

namespace bridge = hefesto::plugin::bridge;
namespace cmd = hefesto::cmd;

constexpr std::size_t kMaxArgs = 40;  // past the 32 a registration accepts: the parser must not care

constexpr std::string_view kTech = R"(tech
format 35
fuzzplugin
end
planes
metal1,m1
metal2,m2
end
types
metal1 metal1,m1
metal2 metal2,m2
end
contact
end
styles
styletype mos
end
compose
end
connect
end
cifoutput
end
cifinput
end
drc
end
extract
end
)";

class Session {
 public:
  Session() {
    (void)cmd::register_all_commands(registry_);
    dispatcher_ = std::make_unique<cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    (void)services_.files().create_directories("/work");
    editor_.cell_session.host = hefesto::cell::make_memory_file_host(services_.files(), "/work");
    (void)services_.files().write_atomic("/work/f.tech", kTech);
    for (const char* line : {"tech load /work/f.tech -noprompt", "cellname create inv", "cellname create top",
                             "scalegrid 1 2"}) {
      (void)hefesto::ui::run_command_line(*dispatcher_, line, cmd::Origin::script);
    }
  }
  [[nodiscard]] const hefesto::editor::EditorState& editor() const { return editor_; }

 private:
  hefesto::platform::PortableServices services_{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project_;
  cmd::ScriptSession script_{project_};
  cmd::CommandRegistry registry_;
  hefesto::editor::EditorState editor_;
  std::unique_ptr<cmd::Dispatcher> dispatcher_;
};

Session& session() {
  static Session s;
  return s;
}

bool parse_type(std::string_view text, bridge::ArgSpec& spec) {
  constexpr std::string_view kNames[] = {"int", "double", "string", "bool", "coord", "layer", "cell"};
  for (std::size_t i = 0; i < std::size(kNames); ++i) {
    if (text == kNames[i]) {
      spec.type = static_cast<bridge::ArgType>(i);
      return true;
    }
  }
  if (text.starts_with("enum(") && text.ends_with(")")) {
    spec.type = bridge::ArgType::enumeration;
    std::string_view values = text.substr(5, text.size() - 6);
    while (!values.empty()) {
      const std::size_t bar = values.find('|');
      spec.enum_values.emplace_back(values.substr(0, bar));
      values = bar == std::string_view::npos ? std::string_view{} : values.substr(bar + 1);
    }
    return true;
  }
  return false;
}

// `name:type[!][=default]`.
bool parse_spec(std::string_view token, bridge::ArgSpec& spec) {
  const std::size_t colon = token.find(':');
  if (colon == std::string_view::npos || colon == 0) {
    return false;
  }
  spec.name = std::string{token.substr(0, colon)};
  std::string_view rest = token.substr(colon + 1);
  if (const std::size_t eq = rest.find('='); eq != std::string_view::npos) {
    spec.default_text = std::string{rest.substr(eq + 1)};
    rest = rest.substr(0, eq);
  }
  if (rest.ends_with("!")) {
    spec.required = true;
    rest.remove_suffix(1);
  }
  return parse_type(rest, spec);
}

// Registration (read_command_desc) refuses an argument name outside
// [a-z][a-z0-9_]{0,47} or declared twice (PLUGIN-REG-002/-005), so such a
// schema never reaches the parser; the harness drops those arguments too.
bool registrable(const bridge::Schema& schema, const bridge::ArgSpec& spec) {
  if (!bridge::valid_command_name(spec.name)) {
    return false;
  }
  for (const bridge::ArgSpec& other : schema.args) {
    if (other.name == spec.name) {
      return false;
    }
  }
  return true;
}

bridge::Schema parse_schema(std::string_view line) {
  bridge::Schema schema;
  while (!line.empty() && schema.args.size() < kMaxArgs) {
    const std::size_t blank = line.find(' ');
    bridge::ArgSpec spec;
    if (parse_spec(line.substr(0, blank), spec) && registrable(schema, spec)) {
      schema.args.push_back(std::move(spec));
    }
    line = blank == std::string_view::npos ? std::string_view{} : line.substr(blank + 1);
  }
  return schema;
}

std::string_view take_line(std::string_view& text) {
  const std::size_t end = text.find('\n');
  const std::string_view line = text.substr(0, end);
  text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
  return line;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  std::string_view text = hefesto::fuzz::as_text(data, size);
  const bridge::Schema schema = parse_schema(take_line(text));
  const bool compat = take_line(text) != "0";
  const hefesto::ui::SplitLine split = hefesto::ui::split_command_line(text);
  const std::vector<std::string> words = split.commands.empty() ? std::vector<std::string>{} : split.commands.front();
  const bridge::ParseContext context{&session().editor(), compat};
  const auto parsed = bridge::parse_args(schema, words, context);
  if (!parsed.ok()) {
    if (parsed.error().code != bridge::codes::kBadArgument) {
      std::abort();
    }
    return 0;
  }
  // The canonical log line replays the same call.
  const bridge::CommandDesc desc{"fuzz", "cmd", "", "", false, schema};
  const cmd::Invocation logged = bridge::canonical_invocation(desc, parsed.value(), cmd::Invocation{});
  const auto replayed = bridge::parse_args(schema, logged.args, context);
  if (!replayed.ok() || replayed.value() != parsed.value()) {
    std::abort();
  }
  (void)bridge::canonical_log_line(desc, parsed.value());
  return 0;
}
