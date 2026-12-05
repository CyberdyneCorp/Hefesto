// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The block manifest reader and writer (capability digital-flow-block-import
// "Block storage and manifest"; block/manifest/manifest.hpp; Q-DIGITAL-13,
// -14, -18). The reader parses with nlohmann/json under the 1 MiB limit (a
// nesting depth above 16 is refused before parsing: the grammar needs 5),
// checks the version first so that a newer manifest is named as such, then
// validates every member against the grammar. The writer is hand-rolled so
// the text is exactly the writing rules' text.
//
// Owner: BLOCK.

#include "hefesto/digital/block/manifest/manifest.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital {

namespace {

using Json = nlohmann::json;

constexpr std::size_t kMaxDepth = 16;

// Verilog-2005 keywords (IEEE 1364-2005 Annex B) and the SystemVerilog
// keywords a LibreLane flow's Yosys front end also reserves.
constexpr std::string_view kVerilogKeywords[] = {
    "always", "and", "assign", "automatic", "begin", "buf", "bufif0", "bufif1", "case", "casex", "casez", "cell",
    "cmos", "config", "deassign", "default", "defparam", "design", "disable", "edge", "else", "end", "endcase",
    "endconfig", "endfunction", "endgenerate", "endmodule", "endprimitive", "endspecify", "endtable", "endtask",
    "event", "for", "force", "forever", "fork", "function", "generate", "genvar", "highz0", "highz1", "if",
    "ifnone", "incdir", "include", "initial", "inout", "input", "instance", "integer", "join", "large",
    "liblist", "library", "localparam", "macromodule", "medium", "module", "nand", "negedge", "nmos", "nor",
    "noshowcancelled", "not", "notif0", "notif1", "or", "output", "parameter", "pmos", "posedge", "primitive",
    "pull0", "pull1", "pulldown", "pullup", "pulsestyle_ondetect", "pulsestyle_onevent", "rcmos", "real",
    "realtime", "reg", "release", "repeat", "rnmos", "rpmos", "rtran", "rtranif0", "rtranif1", "scalared",
    "showcancelled", "signed", "small", "specify", "specparam", "strong0", "strong1", "supply0", "supply1",
    "table", "task", "time", "tran", "tranif0", "tranif1", "tri", "tri0", "tri1", "triand", "trior", "trireg",
    "unsigned", "use", "uwire", "vectored", "wait", "wand", "weak0", "weak1", "while", "wire", "wor", "xnor",
    "xor", "logic", "bit", "byte", "int"};

diag::Diagnostic bad(std::string text) {
  return diag::make(codes::kBadManifest, "invalid block manifest: " + std::move(text));
}

bool is_alpha(char c) noexcept {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

bool is_lower_hex(std::string_view s) noexcept {
  return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) { return is_digit(c) || (c >= 'a' && c <= 'f'); });
}

bool is_decimal(std::string_view s) noexcept {
  const auto dot = s.find('.');
  const std::string_view whole = s.substr(0, dot);
  const auto digits = [](std::string_view d) { return !d.empty() && std::all_of(d.begin(), d.end(), is_digit); };
  return digits(whole) && (dot == std::string_view::npos || digits(s.substr(dot + 1)));
}

// The deepest bracket nesting of JSON text, outside strings.
std::size_t nesting_depth(std::string_view text) noexcept {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
    } else if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

// The members of `object` must be among `allowed` and include `required`.
diag::Status check_members(const Json& object, std::string_view what, std::initializer_list<std::string_view> allowed,
                           std::initializer_list<std::string_view> required) {
  if (!object.is_object()) {
    return bad(std::string{what} + " is not an object");
  }
  for (const auto& item : object.items()) {
    if (std::find(allowed.begin(), allowed.end(), item.key()) == allowed.end()) {
      return bad(std::string{what} + " has the unknown member \"" + item.key() + "\"");
    }
  }
  for (const std::string_view key : required) {
    if (!object.contains(key)) {
      return bad(std::string{what} + " has no member \"" + std::string{key} + "\"");
    }
  }
  return diag::Done{};
}

diag::Outcome<std::string> string_member(const Json& object, std::string_view what, std::string_view key) {
  const Json& value = object.at(key);
  if (!value.is_string()) {
    return bad(std::string{what} + " member \"" + std::string{key} + "\" is not a string");
  }
  return value.get<std::string>();
}

diag::Status optional_string(const Json& object, std::string_view what, std::string_view key,
                             std::optional<std::string>& out) {
  if (!object.contains(key)) {
    return diag::Done{};
  }
  auto value = string_member(object, what, key);
  if (!value) {
    return value.error();
  }
  out = std::move(value).value();
  return diag::Done{};
}

diag::Outcome<PdkInfo> read_pdk(const Json& json) {
  if (auto ok = check_members(json, "pdk", {"name", "version", "scl"}, {"name", "version"}); !ok) {
    return ok.error();
  }
  PdkInfo pdk;
  auto name = string_member(json, "pdk", "name");
  auto version = string_member(json, "pdk", "version");
  if (!name || !version) {
    return !name ? name.error() : version.error();
  }
  pdk.name = std::move(name).value();
  pdk.version = std::move(version).value();
  if (auto scl = optional_string(json, "pdk", "scl", pdk.scl); !scl) {
    return scl.error();
  }
  return pdk;
}

std::optional<SourceKind> parse_kind(std::string_view text) noexcept {
  if (text == "run") {
    return SourceKind::run;
  }
  if (text == "macro") {
    return SourceKind::macro;
  }
  if (text == "files") {
    return SourceKind::files;
  }
  return std::nullopt;
}

diag::Outcome<SourceInfo> read_source(const Json& json) {
  if (auto ok = check_members(json, "source", {"kind", "origin", "librelane_version", "run_tag"}, {"kind", "origin"});
      !ok) {
    return ok.error();
  }
  SourceInfo source;
  auto kind = string_member(json, "source", "kind");
  auto origin = string_member(json, "source", "origin");
  if (!kind || !origin) {
    return !kind ? kind.error() : origin.error();
  }
  const auto parsed = parse_kind(kind.value());
  if (!parsed) {
    return bad("source kind \"" + kind.value() + "\" is not run, macro or files");
  }
  source.kind = *parsed;
  source.origin = std::move(origin).value();
  if (auto v = optional_string(json, "source", "librelane_version", source.librelane_version); !v) {
    return v.error();
  }
  if (auto t = optional_string(json, "source", "run_tag", source.run_tag); !t) {
    return t.error();
  }
  return source;
}

diag::Outcome<ViewFile> read_file(const Json& json, const std::string& view) {
  const std::string what = "a file of view \"" + view + "\"";
  if (auto ok = check_members(json, what, {"path", "sha256", "bytes"}, {"path", "sha256", "bytes"}); !ok) {
    return ok.error();
  }
  ViewFile file;
  auto path = string_member(json, what, "path");
  auto sha = string_member(json, what, "sha256");
  if (!path || !sha) {
    return !path ? path.error() : sha.error();
  }
  if (!json.at("bytes").is_number_unsigned()) {
    return bad(what + " has a \"bytes\" member that is not a non-negative integer");
  }
  if (!is_lower_hex(sha.value())) {
    return bad(what + " has a \"sha256\" that is not 64 lower-case hex digits");
  }
  if (!is_safe_relative_path(path.value())) {
    return diag::make(codes::kPathOutside, "block manifest path \"" + path.value() +
                                               "\" is absolute, contains '..' or leaves the block folder");
  }
  file.path = std::move(path).value();
  file.sha256 = std::move(sha).value();
  file.bytes = json.at("bytes").get<std::uint64_t>();
  return file;
}

diag::Outcome<FileList> read_file_list(const Json& json, const std::string& view, const ManifestLimits& limits) {
  if (!json.is_array() || json.empty()) {
    return bad("view \"" + view + "\" has no file list");
  }
  if (json.size() > limits.files_per_view) {
    return diag::make(codes::kBlockLimit, "view \"" + view + "\" lists " + std::to_string(json.size()) +
                                              " files, above the limit of " +
                                              std::to_string(limits.files_per_view) + " files per view");
  }
  FileList files;
  for (const Json& item : json) {
    auto file = read_file(item, view);
    if (!file) {
      return file.error();
    }
    files.push_back(std::move(file).value());
  }
  return files;
}

diag::Status read_corners(const Json& json, const std::string& view, const ManifestLimits& limits, ViewEntry& entry) {
  if (json.empty()) {
    return bad("view \"" + view + "\" has an empty corner map");
  }
  if (json.size() > limits.corners_per_view) {
    return diag::make(codes::kBlockLimit, "view \"" + view + "\" has " + std::to_string(json.size()) +
                                              " corner keys, above the limit of " +
                                              std::to_string(limits.corners_per_view));
  }
  std::vector<std::string> keys;
  for (const auto& item : json.items()) {
    auto files = read_file_list(item.value(), view, limits);
    if (!files) {
      return files.error();
    }
    keys.push_back(item.key());
    entry.corners.emplace(item.key(), std::move(files).value());
  }
  return check_corner_keys(view, keys);
}

bool is_view_id(std::string_view id) noexcept {
  return !id.empty() && id.size() <= 32 && (id[0] >= 'a' && id[0] <= 'z') &&
         std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || is_digit(c) || c == '_'; });
}

diag::Status read_views(const Json& json, const ManifestLimits& limits, Manifest& manifest) {
  if (!json.is_object()) {
    return bad("\"views\" is not an object");
  }
  if (json.size() > limits.views) {
    return diag::make(codes::kBlockLimit, "the block has " + std::to_string(json.size()) +
                                              " views, above the limit of " + std::to_string(limits.views));
  }
  for (const auto& item : json.items()) {
    if (!is_view_id(item.key())) {
      return bad("\"" + item.key() + "\" is not a view id");
    }
    ViewEntry entry;
    entry.cornered = item.value().is_object();
    diag::Status read = diag::Done{};
    if (entry.cornered) {
      read = read_corners(item.value(), item.key(), limits, entry);
    } else if (auto files = read_file_list(item.value(), item.key(), limits); files) {
      entry.files = std::move(files).value();
    } else {
      read = files.error();
    }
    if (!read) {
      return read.error();
    }
    manifest.views.emplace(item.key(), std::move(entry));
  }
  return diag::Done{};
}

diag::Outcome<CheckFinding> read_check(const Json& json) {
  if (auto ok = check_members(json, "a check", {"check", "severity", "message"}, {"check", "severity", "message"});
      !ok) {
    return ok.error();
  }
  const Json& number = json.at("check");
  if (!number.is_number_unsigned() || number.get<std::uint64_t>() < 1 || number.get<std::uint64_t>() > 5) {
    return bad("a check number is not 1 to 5");
  }
  auto severity = string_member(json, "a check", "severity");
  auto message = string_member(json, "a check", "message");
  if (!severity || !message) {
    return !severity ? severity.error() : message.error();
  }
  if (severity.value() != "warning" && severity.value() != "error") {
    return bad("check severity \"" + severity.value() + "\" is not warning or error");
  }
  return CheckFinding{static_cast<int>(number.get<std::uint64_t>()), severity.value() == "error",
                      std::move(message).value()};
}

diag::Status read_checks(const Json& json, Manifest& manifest) {
  if (!json.is_array()) {
    return bad("\"checks\" is not an array");
  }
  for (const Json& item : json) {
    auto check = read_check(item);
    if (!check) {
      return check.error();
    }
    manifest.checks.push_back(std::move(check).value());
  }
  return diag::Done{};
}

diag::Status read_version(const Json& json, Manifest& manifest) {
  if (!json.is_object() || !json.contains("hefesto_block")) {
    return bad("no \"hefesto_block\" format version");
  }
  const Json& version = json.at("hefesto_block");
  if (!version.is_number_unsigned() || version.get<std::uint64_t>() < 1) {
    return bad("\"hefesto_block\" is not a positive integer");
  }
  if (version.get<std::uint64_t>() > static_cast<std::uint64_t>(kManifestVersion)) {
    return diag::make(codes::kBadManifest, "block manifest format version " +
                                               std::to_string(version.get<std::uint64_t>()) +
                                               " is newer than version " + std::to_string(kManifestVersion) +
                                               ", the newest this build reads");
  }
  manifest.format_version = kManifestVersion;
  return diag::Done{};
}

diag::Status read_head(const Json& json, Manifest& manifest) {
  auto name = string_member(json, "the manifest", "name");
  if (!name) {
    return name.error();
  }
  if (auto valid = check_block_name(name.value()); !valid) {
    return valid.error();
  }
  manifest.name = std::move(name).value();
  auto representation = string_member(json, "the manifest", "representation");
  if (!representation) {
    return representation.error();
  }
  const auto parsed = parse_representation(representation.value());
  if (!parsed) {
    return bad("representation \"" + representation.value() + "\" is not abstract or full");
  }
  manifest.representation = *parsed;
  return diag::Done{};
}

diag::Status read_options(const Json& json, Manifest& manifest) {
  if (json.contains("halo")) {
    const Json& halo = json.at("halo");
    if (!halo.is_string() || !is_decimal(halo.get<std::string>())) {
      return bad("\"halo\" is not a non-negative decimal string");
    }
    manifest.halo = halo.get<std::string>();
  }
  if (json.contains("extraction")) {
    const Json& extraction = json.at("extraction");
    if (!extraction.is_string() || (extraction != "abstract" && extraction != "transistor")) {
      return bad("\"extraction\" is not abstract or transistor");
    }
    manifest.extraction = extraction == "transistor" ? Extraction::transistor : Extraction::abstract;
  }
  return json.contains("checks") ? read_checks(json.at("checks"), manifest) : diag::Status{diag::Done{}};
}

diag::Status read_body(const Json& json, const ManifestLimits& limits, Manifest& manifest) {
  if (auto ok = check_members(json, "the manifest",
                              {"hefesto_block", "name", "representation", "pdk", "source", "views", "halo",
                               "extraction", "checks"},
                              {"name", "representation", "pdk", "source", "views"});
      !ok) {
    return ok.error();
  }
  if (auto head = read_head(json, manifest); !head) {
    return head.error();
  }
  auto pdk = read_pdk(json.at("pdk"));
  if (!pdk) {
    return pdk.error();
  }
  manifest.pdk = std::move(pdk).value();
  auto source = read_source(json.at("source"));
  if (!source) {
    return source.error();
  }
  manifest.source = std::move(source).value();
  if (auto views = read_views(json.at("views"), limits, manifest); !views) {
    return views.error();
  }
  return read_options(json, manifest);
}

// True when `candidate` does not exist on the local disk, or resolves (all
// symlinks followed) to a path strictly inside the resolved `root`.
bool resolves_inside(const platform::Path& root, const platform::Path& candidate) {
  std::error_code ec;
  if (!std::filesystem::exists(std::filesystem::symlink_status(candidate, ec))) {
    return true;
  }
  const platform::Path real = std::filesystem::weakly_canonical(candidate, ec);
  if (ec) {
    return false;
  }
  const auto [r, p] = std::mismatch(root.begin(), root.end(), real.begin(), real.end());
  return r == root.end() && p != real.end();
}

// --- writer -------------------------------------------------------------

std::string json_string(std::string_view text) {
  return Json(std::string{text}).dump(-1, ' ', false, Json::error_handler_t::replace);
}

void write_file_list(std::string& out, const FileList& files, const std::string& indent) {
  out += "[\n";
  for (std::size_t i = 0; i < files.size(); ++i) {
    const ViewFile& f = files[i];
    out += indent + "  {\"path\": " + json_string(f.path) + ", \"sha256\": " + json_string(f.sha256) +
           ", \"bytes\": " + std::to_string(f.bytes) + "}";
    out += i + 1 < files.size() ? ",\n" : "\n";
  }
  out += indent + "]";
}

void write_view(std::string& out, const ViewEntry& view) {
  if (!view.cornered) {
    write_file_list(out, view.files, "    ");
    return;
  }
  out += "{\n";
  std::size_t i = 0;
  for (const auto& [key, files] : view.corners) {
    out += "      " + json_string(key) + ": ";
    write_file_list(out, files, "      ");
    out += ++i < view.corners.size() ? ",\n" : "\n";
  }
  out += "    }";
}

void write_views(std::string& out, const std::map<std::string, ViewEntry>& views) {
  if (views.empty()) {
    out += "  \"views\": {}";
    return;
  }
  out += "  \"views\": {\n";
  std::size_t i = 0;
  for (const auto& [id, view] : views) {
    out += "    " + json_string(id) + ": ";
    write_view(out, view);
    out += ++i < views.size() ? ",\n" : "\n";
  }
  out += "  }";
}

std::string pdk_text(const PdkInfo& pdk) {
  std::string out = "{\"name\": " + json_string(pdk.name) + ", \"version\": " + json_string(pdk.version);
  if (pdk.scl) {
    out += ", \"scl\": " + json_string(*pdk.scl);
  }
  return out + "}";
}

std::string source_text(const SourceInfo& source) {
  std::string out = "{\"kind\": " + json_string(source_kind_name(source.kind)) + ", \"origin\": " + json_string(source.origin);
  if (source.librelane_version) {
    out += ", \"librelane_version\": " + json_string(*source.librelane_version);
  }
  if (source.run_tag) {
    out += ", \"run_tag\": " + json_string(*source.run_tag);
  }
  return out + "}";
}

void write_checks(std::string& out, const std::vector<CheckFinding>& checks) {
  out += ",\n  \"checks\": [\n";
  for (std::size_t i = 0; i < checks.size(); ++i) {
    const CheckFinding& c = checks[i];
    out += "    {\"check\": " + std::to_string(c.check) + ", \"severity\": " +
           (c.error ? "\"error\"" : "\"warning\"") + ", \"message\": " + json_string(c.message) + "}";
    out += i + 1 < checks.size() ? ",\n" : "\n";
  }
  out += "  ]";
}

}  // namespace

std::string_view representation_name(Representation r) noexcept {
  return r == Representation::full ? "full" : "abstract";
}

std::optional<Representation> parse_representation(std::string_view text) noexcept {
  if (text == "full") {
    return Representation::full;
  }
  if (text == "abstract") {
    return Representation::abstract;
  }
  return std::nullopt;
}

std::string_view extraction_name(Extraction e) noexcept {
  return e == Extraction::transistor ? "transistor" : "abstract";
}

std::string_view source_kind_name(SourceKind k) noexcept {
  switch (k) {
    case SourceKind::run:
      return "run";
    case SourceKind::macro:
      return "macro";
    case SourceKind::files:
      break;
  }
  return "files";
}

const ViewEntry* Manifest::view(std::string_view id) const {
  const auto it = views.find(std::string{id});
  return it == views.end() ? nullptr : &it->second;
}

std::vector<const ViewFile*> Manifest::all_files() const {
  std::vector<const ViewFile*> out;
  for (const auto& entry : views) {
    for (const ViewFile& f : entry.second.files) {
      out.push_back(&f);
    }
    for (const auto& corner : entry.second.corners) {
      for (const ViewFile& f : corner.second) {
        out.push_back(&f);
      }
    }
  }
  return out;
}

diag::Outcome<Manifest> parse_manifest(std::string_view text, const ManifestLimits& limits) {
  if (text.size() > limits.manifest_bytes) {
    return diag::make(codes::kBlockLimit, "block manifest of " + std::to_string(text.size()) +
                                              " bytes exceeds the limit of " +
                                              std::to_string(limits.manifest_bytes / kMiB) + " MiB");
  }
  if (nesting_depth(text) > kMaxDepth) {
    return bad("nesting deeper than " + std::to_string(kMaxDepth) + " levels");
  }
  const Json json = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (json.is_discarded()) {
    return bad("not JSON");
  }
  Manifest manifest;
  if (auto version = read_version(json, manifest); !version) {
    return version.error();
  }
  if (auto body = read_body(json, limits, manifest); !body) {
    return body.error();
  }
  return manifest;
}

std::string write_manifest(const Manifest& manifest) {
  std::string out = "{\n";
  out += "  \"hefesto_block\": " + std::to_string(kManifestVersion) + ",\n";
  out += "  \"name\": " + json_string(manifest.name) + ",\n";
  out += "  \"representation\": " + json_string(representation_name(manifest.representation)) + ",\n";
  out += "  \"pdk\": " + pdk_text(manifest.pdk) + ",\n";
  out += "  \"source\": " + source_text(manifest.source) + ",\n";
  write_views(out, manifest.views);
  if (manifest.halo != "0") {
    out += ",\n  \"halo\": " + json_string(manifest.halo);
  }
  if (manifest.extraction != Extraction::abstract) {
    out += ",\n  \"extraction\": " + json_string(extraction_name(manifest.extraction));
  }
  if (!manifest.checks.empty()) {
    write_checks(out, manifest.checks);
  }
  out += "\n}\n";
  return out;
}

bool is_block_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > kMaxBlockName || !is_alpha(name[0])) {
    return false;
  }
  const bool chars =
      std::all_of(name.begin(), name.end(), [](char c) { return is_alpha(c) || is_digit(c) || c == '$'; });
  const auto* keywords_end = std::end(kVerilogKeywords);
  return chars && std::find(std::begin(kVerilogKeywords), keywords_end, name) == keywords_end;
}

diag::Status check_block_name(std::string_view name) {
  if (is_block_name(name)) {
    return diag::Done{};
  }
  return diag::make(codes::kBadName, "block name \"" + std::string{name} +
                                         "\" is not a Verilog identifier of at most 128 bytes "
                                         "([A-Za-z_][A-Za-z0-9_$]*, not a keyword)");
}

bool is_corner_key(std::string_view key) noexcept {
  // A key made only of dots ("." or "..") would name the view folder or its
  // parent as the corner folder.
  const bool dots = std::all_of(key.begin(), key.end(), [](char c) { return c == '.'; });
  return !key.empty() && !dots && std::all_of(key.begin(), key.end(), [](char c) {
    return is_alpha(c) || is_digit(c) || c == '.' || c == '*' || c == '-';
  });
}

std::string corner_folder(std::string_view key) {
  std::string out{key};
  std::replace(out.begin(), out.end(), '*', '_');
  return out;
}

diag::Status check_corner_keys(std::string_view view, const std::vector<std::string>& keys) {
  std::map<std::string, std::string> folders;
  for (const std::string& key : keys) {
    if (!is_corner_key(key)) {
      return diag::make(codes::kBadName, "corner key \"" + key + "\" of view " + std::string{view} +
                                             " uses characters outside [A-Za-z0-9_.*-] or only dots");
    }
    const auto [it, fresh] = folders.emplace(corner_folder(key), key);
    if (!fresh) {
      return diag::make(codes::kBadName, "corner keys \"" + it->second + "\" and \"" + key + "\" of view " +
                                             std::string{view} + " map to the same folder \"" + it->first + "\"");
    }
  }
  return diag::Done{};
}

bool is_safe_relative_path(std::string_view path) noexcept {
  if (path.empty() || path.front() == '/' || path.find('\\') != std::string_view::npos ||
      path.find('\0') != std::string_view::npos) {
    return false;
  }
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t slash = std::min(path.find('/', start), path.size());
    const std::string_view segment = path.substr(start, slash - start);
    if (segment.empty() || segment == "." || segment == "..") {
      return false;
    }
    start = slash + 1;
  }
  return true;
}

diag::Status check_manifest_paths(const Manifest& manifest, const platform::Path& block_dir) {
  std::error_code root_error;
  const platform::Path root = std::filesystem::weakly_canonical(block_dir, root_error);
  for (const ViewFile* file : manifest.all_files()) {
    // A block folder that cannot be resolved refuses every path: the
    // symlink check is never skipped (task 3.2, checked before any read).
    const bool lexical = is_safe_relative_path(file->path);
    const bool inside = lexical && !root_error && resolves_inside(root, block_dir / file->path);
    if (!inside) {
      return diag::make(codes::kPathOutside, "block " + manifest.name + ": manifest path \"" + file->path +
                                                 "\" is absolute, contains '..' or leaves the block folder");
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::digital
