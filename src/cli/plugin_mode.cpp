// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugins in hefesto-cli (plugin_mode.hpp).
// Owner: LOADER (m13-plugins design D3, D8).

#include "plugin_mode.hpp"

#include <cstdlib>
#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/plugin/fault/codes.hpp"
#include "hefesto/plugin/loader/builtin_table.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"
#include "hefesto/plugin/perm/state_store.hpp"
#include "hefesto/plugin/registry/discovery.hpp"
#include "hefesto/plugin/registry/plugin_command.hpp"
#include "hefesto/plugin/script/script_plugin.hpp"
#include "hefesto/version.hpp"
#include "plugin_breadcrumb_posix.hpp"
#include "plugin_loader_posix.hpp"

namespace hefesto::cli {

namespace {

namespace codes = hefesto::diag::codes;

constexpr int kOk = 0;
constexpr int kFailure = 1;
constexpr int kUsage = 2;

std::vector<std::string> split_list(std::string_view text) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto comma = text.find(',', start);
    const auto part = text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    if (!part.empty()) {
      out.emplace_back(part);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    start = comma + 1;
  }
  return out;
}

bool is_value_option(std::string_view arg, std::string_view name) {
  return arg == name || (arg.starts_with(name) && arg.size() > name.size() && arg[name.size()] == '=');
}

// `<id>[@<range>]` as a resolution request.
hefesto::diag::Outcome<plugin::registry::Request> parse_request(std::string_view text) {
  const auto at = text.find('@');
  const std::string id{text.substr(0, at)};
  const std::string range_text = at == std::string_view::npos ? "*" : std::string{text.substr(at + 1)};
  const auto range = plugin::manifest::Range::parse(range_text);
  if (!plugin::manifest::valid_id(id) || !range) {
    return hefesto::diag::make(codes::kCliUsage, "--plugin expects <id>[@<range>], got '" + std::string{text} + "'");
  }
  return plugin::registry::Request{id, *range, range_text};
}

std::filesystem::path env_path(const char* name) {
  const char* value = std::getenv(name);  // NOLINT(concurrency-mt-unsafe): read once at startup
  return value != nullptr ? std::filesystem::path{value} : std::filesystem::path{};
}

plugin::manifest::SemVer host_version() {
  return plugin::manifest::SemVer::parse(version()).value_or(plugin::manifest::SemVer{});
}

void print(std::FILE* stream, std::string_view text) {
  std::fwrite(text.data(), 1, text.size(), stream);
  std::fputc('\n', stream);
}

}  // namespace

namespace {

// The plugin flags without a value; false when `arg` is none of them.
bool parse_plugin_flag(std::string_view arg, PluginCliOptions& options) {
  if (arg == "--no-plugins") {
    options.no_plugins = true;
  } else if (arg == "--developer-mode") {
    options.developer_mode = true;
  } else if (arg == "--safe-mode") {
    options.safe_mode = true;
  } else {
    return false;
  }
  return true;
}

void add_plugin_request(std::string_view text, PluginCliOptions& options, std::optional<std::string>& error) {
  if (auto request = parse_request(text); !request) {
    error = request.error().text;
  }
  options.only.emplace_back(text);
}

}  // namespace

bool parse_plugin_option(std::string_view arg, const OptionValue& value, PluginCliOptions& options,
                         std::optional<std::string>& error) {
  if (parse_plugin_flag(arg, options)) {
    return true;
  }
  for (const std::string_view name : {"--plugin-path", "--plugin", "--yes-permissions"}) {
    if (!is_value_option(arg, name)) {
      continue;
    }
    const auto v = value(name);
    if (!v) {
      return true;  // the missing value is already reported
    }
    if (name == "--plugin-path") {
      options.paths.emplace_back(*v);
    } else if (name == "--plugin") {
      add_plugin_request(*v, options, error);
    } else {
      options.yes_permissions = split_list(*v);
    }
    return true;
  }
  return false;
}

std::string plugin_usage_text() {
  return "  --no-plugins              load no plugin\n"
         "  --plugin <id>[@<range>]   load only these plugins (and what they need); repeatable\n"
         "  --plugin-path <dir>       an extra plugin root (needs --developer-mode); repeatable\n"
         "  --developer-mode          allow unsigned plugins and extra plugin roots\n"
         "  --safe-mode               load no third-party plugin\n"
         "  --yes-permissions <list>  grant these permissions (comma-separated) to unsigned and\n"
         "                            development-root plugins; a plugin declaring another one\n"
         "                            is not loaded (PLUGIN-SEC-004)\n";
}

hefesto::diag::Outcome<plugin::Options> runtime_options(const PluginCliOptions& options) {
  plugin::Options out;
  out.plugins = !options.no_plugins;
  out.safe_mode = options.safe_mode;
  out.developer_mode = options.developer_mode;
  out.extra_roots = options.paths;
  out.yes_permissions = options.yes_permissions.value_or(std::vector<std::string>{});
  for (const auto& text : options.only) {
    auto request = parse_request(text);
    if (!request) {
      return request.error();
    }
    out.only.push_back(std::move(request).value());
  }
  return out;
}

std::vector<plugin::registry::Root> host_roots() {
  return plugin::registry::standard_roots(plugin::build_platform(), env_path("HOME"), env_path("XDG_DATA_HOME"),
                                          plugin::registry::HostKind::cli);
}

std::filesystem::path host_app_data() {
  return plugin::registry::app_data_dir(plugin::build_platform(), env_path("HOME"), env_path("XDG_DATA_HOME"));
}

namespace {

// Records `enabled` for `id`, keeping the rest of the stored state.
hefesto::diag::Status store_enabled(plugin::perm::StateStore& store, std::string_view id, bool enabled) {
  auto state = store.load();
  if (!state) {
    return state.error();
  }
  state.value().plugins[std::string{id}].enabled = enabled;
  return store.save(state.value());
}

}  // namespace

void bind_state_store(plugin::Services& services, plugin::perm::StateStore& store) {
  services.stored_enabled = [&store](std::string_view id) -> std::optional<bool> {
    const auto state = store.load();
    if (!state) {
      return std::nullopt;  // reported once when the session starts (PLUGIN-SEC-002)
    }
    const auto it = state.value().plugins.find(id);
    return it == state.value().plugins.end() ? std::nullopt : std::optional<bool>{it->second.enabled};
  };
  services.store_enabled = [&store](std::string_view id, bool enabled) { return store_enabled(store, id, enabled); };
}

namespace {

// The previous session's open breadcrumb is reported (PLUGIN-FAULT-002).
// With --no-plugins the file is only read. Otherwise it is held for a moment:
// a reported record is marked seen (the span is started and marked clean, as
// the session that held it for its whole run used to do), and the file is
// closed again: the session writes in memory until its first native plugin
// loads (open_breadcrumb_file). A file another running session holds reports
// nothing: its open records are no crash.
void report_previous_session(const PluginCliOptions& options, const std::filesystem::path& path,
                             hefesto::diag::DiagnosticSink& sink) {
  std::unique_ptr<plugin::BreadcrumbStore> store;
  if (options.no_plugins) {
    store = PosixBreadcrumbStore::read(path);  // read only: nothing loads, nothing is written
  } else {
    store = PosixBreadcrumbStore::open(path).store;  // busy or failing: nothing to report
  }
  if (!store) {
    return;
  }
  const auto previous = plugin::fault::check_previous_session(*store);
  if (!previous) {
    return;
  }
  sink.emit(plugin::fault::previous_session_warning(*previous));
  if (!options.no_plugins) {
    plugin::fault::Breadcrumb seen{store->bytes()};
    seen.start_session();
    seen.mark_clean();
  }
}

// Services::breadcrumbs: the file this session writes from its first native
// plugin on, locked until the session ends; null when another session holds
// it, or when it cannot be mapped (PLUGIN-FAULT-003): kept in memory.
std::unique_ptr<plugin::BreadcrumbStore> open_breadcrumb_file(const std::filesystem::path& path,
                                                              hefesto::diag::DiagnosticSink& sink) {
  auto opened = PosixBreadcrumbStore::open(path);
  if (!opened.store && !opened.busy) {
    sink.emit(hefesto::diag::make(plugin::fault::codes::kNoBreadcrumbFile,
                                  "plugin breadcrumbs are kept in memory only: " + opened.error));
  }
  return std::move(opened.store);
}

}  // namespace

PluginSession::PluginSession(const PluginCliOptions& options, platform::FileSystem& files,
                             hefesto::cmd::CommandRegistry& registry, hefesto::diag::DiagnosticSink& sink,
                             platform::TaskExecutor* tasks)
    : loader_(std::make_unique<PosixNativeLoader>()),
      state_(std::make_unique<plugin::perm::StateStore>(files, host_app_data())) {
  report_previous_session(options, breadcrumb_path(), sink);
  if (const auto stored = state_->load(); !stored) {
    sink.emit(stored.error());  // an unreadable state.json is ignored, never overwritten silently
  }
  plugin::Services services;
  services.files = &files;
  services.loader = loader_.get();
  services.commands = &registry;
  services.sink = &sink;
  services.platform = loader_->platform();
  services.roots = host_roots();
  services.builtins = plugin::loader::builtin_plugins();
  services.host_version = host_version();
  // Script plugins: the bridge, editor and settings come from the session
  // the Runtime is attached to (SCRIPT, script::make_factory).
  plugin::script::Host script_host;
  script_host.files = &files;
  script_host.app_data = host_app_data();
  script_host.developer_mode = options.developer_mode;
  services.script_factory = plugin::script::make_factory(std::move(script_host));
  bind_state_store(services, *state_);
  services.tasks = tasks;
  services.breadcrumbs = [this, &sink, path = breadcrumb_path()]() -> plugin::BreadcrumbStore* {
    breadcrumbs_ = open_breadcrumb_file(path, sink);
    return breadcrumbs_.get();
  };
  auto policy = runtime_options(options);
  runtime_ = std::make_unique<plugin::Runtime>(std::move(services),
                                               policy ? std::move(policy).value() : plugin::Options{});
}

PluginSession::~PluginSession() = default;

void PluginSession::start(hefesto::cmd::Dispatcher& dispatcher, const std::filesystem::path& project_root) {
  runtime_->attach(dispatcher, project_root);
  runtime_->start();
}

bool is_plugin_argv(std::span<const std::string_view> args) noexcept {
  return !args.empty() && args.front() == "plugin";
}

int run_plugin_argv(std::span<const std::string_view> args, std::FILE* out, std::FILE* err) {
  const std::vector<std::string> words(args.begin(), args.end());
  const bool list = !words.empty() && words[0] == "list" && (words.size() == 1 || (words.size() == 2 && words[1] == "--json"));
  const bool on_id = words.size() == 2 && (words[0] == "info" || words[0] == "enable" || words[0] == "disable");
  if (!list && !on_id) {
    print(err, hefesto::diag::format_text(hefesto::diag::make(codes::kCliUsage,
                                            "usage: hefesto-cli plugin list [--json] | info <id> | enable <id> | "
                                            "disable <id>")));
    return kUsage;
  }
  platform::LocalFileSystem files;
  hefesto::diag::CollectingSink sink;
  PosixNativeLoader loader;
  plugin::Services services;
  services.files = &files;
  services.loader = &loader;
  services.sink = &sink;
  services.platform = loader.platform();
  services.roots = host_roots();
  services.builtins = plugin::loader::builtin_plugins();
  services.host_version = host_version();
  plugin::Runtime runtime(std::move(services), plugin::Options{});
  runtime.survey();
  if (list) {
    const auto plugins = runtime.list();
    print(out, words.size() == 2 ? plugin::format_list_json(plugins) : plugin::format_list_text(plugins));
    return kOk;
  }
  const auto info = runtime.info(words[1]);
  if (!info) {
    print(err, hefesto::diag::format_text(hefesto::diag::make("PLUGIN-LOAD-009", "no plugin " + words[1] + " is installed")));
    return kFailure;
  }
  if (words[0] == "info") {
    print(out, plugin::format_info(*info));
    return kOk;
  }
  // enable / disable record the decision in <app data>/plugins/state.json;
  // the next session applies it (this process loads nothing).
  plugin::perm::StateStore store(files, host_app_data());
  if (auto stored = store_enabled(store, words[1], words[0] == "enable"); !stored) {
    print(err, hefesto::diag::format_text(stored.error()));
    return kFailure;
  }
  return kOk;
}

}  // namespace hefesto::cli
