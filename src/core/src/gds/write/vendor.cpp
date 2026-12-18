// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Verbatim copy of read-only cells (gds-write "Verbatim copy of read-only
// cells", Q-MASK-216; see vendor.hpp). Ports Magic 8.3.694 (fc5daa9e)
// calma/CalmaWrite.c CalmaOpenVendorGDS and the copy branch of
// calmaProcessDef, Copyright (C) 1985, 1990 Regents of the University of
// California (see THIRD_PARTY_NOTICES.md).
//
// The structure's bytes are read once, as Magic's one fread: a plain
// vendor file is held in memory by its source, and [start, end) is a view
// of it; a gzip one is inflated into a buffer. Each vendor file is opened
// once per write (VendorIo::opened), not once per cell. The SNAME passes
// walk the records of that view without copying them.
//
// Differences from Magic, for malformed or huge input only:
// - nothing is written before every check has passed, as in Magic; a
//   buffer holds only the bytes the stream has, never the size GDS_END
//   claims;
// - a negative GDS_START is a bad reference (Magic allocates a negative
//   size);
// - Magic's two "Size of data requested" / "Length of data read" lines have
//   no line feed; they are one message here.
// Owner: GDSW.

#include <algorithm>
#include <array>
#include <functional>
#include <span>
#include <unordered_map>
#include <unordered_set>

#include "codes.hpp"
#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/use_index.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/read/vendor.hpp"
#include "hefesto/gds/stream/values.hpp"
#include "vendor.hpp"
#include "vendor_oasis.hpp"

namespace hefesto::gds::detail {

namespace {

constexpr std::size_t kChunk = 64 * 1024;
constexpr std::int64_t kRecordMax = 65535;  // CALMARECORDMAX
constexpr std::string_view kFallback = "Calma output error:  Can't write cell from vendor GDS.  Using magic's internal definition";

std::uint8_t byte_at(std::span<const std::byte> bytes, std::size_t i) {
  return std::to_integer<std::uint8_t>(bytes[i]);
}

// Reads up to `out.size()` bytes; the count read (short only at the end).
diag::Outcome<std::size_t> read_up_to(ByteSource& source, std::span<std::byte> out) {
  std::size_t total = 0;
  while (total < out.size()) {
    diag::Outcome<std::size_t> got = source.read(out.subspan(total));
    if (!got.ok()) {
      return got.error();
    }
    if (got.value() == 0) {
      break;
    }
    total += got.value();
  }
  return total;
}

// The path `name` opens as on `path` and `library`, only when the file
// found has that name (PaZOpen adds no compressed counterpart).
std::optional<platform::Path> exact(cell::LookupContext& ctx, const std::string& name,
                                    const std::vector<std::string>& path, const std::vector<std::string>* library) {
  std::optional<cell::FoundFile> found = cell::search_file(ctx, name, path, library);
  if (found && found->path.filename() == platform::Path{name}.filename()) {
    return found->path;
  }
  return std::nullopt;
}

std::optional<platform::Path> find_vendor_path(VendorIo& io, const db::CellDef& def, const std::string& name) {
  const editor::EditorState& editor = *io.prepared.editor;
  diag::NullSink quiet;
  // The prepare phase's snapshot: this runs on the emit worker (design D16).
  cell::LookupContext ctx{io.files(), editor.search_paths, io.prepared.path_variables, quiet};
  if (auto p = exact(ctx, name, editor.search_paths.path, &editor.search_paths.library)) {
    return p;
  }
  if (auto p = exact(ctx, name + ".gz", editor.search_paths.path, &editor.search_paths.library)) {
    return p;
  }
  const std::string mag = def.file_path().generic_string();
  const std::size_t slash = mag.rfind('/');
  if (name.empty() || name.front() == '/' || name.front() == '~' || name.front() == '$' ||
      slash == std::string::npos) {
    return std::nullopt;
  }
  const std::string relative = mag.substr(0, slash) + "/" + name;
  const std::vector<std::string> dot{"."};
  if (auto p = exact(ctx, relative, dot, nullptr)) {
    return p;
  }
  return exact(ctx, relative + ".gz", dot, nullptr);
}

// [start, end) of the copy and whether it is old style (GDS_BEGIN).
struct CopySpan {
  std::int64_t start = 0;
  std::int64_t end = 0;
  bool old_style = false;

  [[nodiscard]] std::uint64_t size() const noexcept { return static_cast<std::uint64_t>(end - start); }
};

CopySpan copy_span(const db::CellDef& def) {
  CopySpan span;
  span.end = property_integer(def, "GDS_END").value_or(0);
  const std::optional<std::int64_t> begin = property_integer(def, "GDS_BEGIN");
  span.old_style = begin.has_value();
  span.start = begin ? *begin : property_integer(def, "GDS_START").value_or(0);
  return span;
}

void fallback(const VendorIo& io, std::string first) {
  io.report(codes::kVendorCheck, std::move(first) + "\n" + std::string{kFallback});
}

// The `window` bytes before `start` (fewer at the file's start); nullopt
// when they cannot be read.
std::optional<std::vector<std::byte>> bytes_before(ByteSource& source, std::int64_t start, std::int64_t window) {
  const std::int64_t block_start = std::max<std::int64_t>(0, start - window);
  const auto block_size = static_cast<std::size_t>(start - block_start);
  std::vector<std::byte> block(block_size);
  diag::Outcome<std::size_t> got = source.seek(static_cast<std::uint64_t>(block_start)).ok()
                                       ? read_up_to(source, block)
                                       : diag::Outcome<std::size_t>{std::size_t{0}};
  if (!got.ok() || got.value() != block_size) {
    return std::nullopt;
  }
  return block;
}

// The STRNAME header search of a new-style copy: the payload of the
// shortest even record length r >= 6 whose header `r>>8, r&0xff, 06, 06`
// ends at the end of `block`.
std::optional<std::string> strname_ending(std::span<const std::byte> block) {
  for (std::size_t length = 6; length <= block.size(); length += 2) {
    const std::size_t at = block.size() - length;
    if (byte_at(block, at) == ((length >> 8U) & 0xffU) && byte_at(block, at + 1) == (length & 0xffU) &&
        byte_at(block, at + 2) == 0x06 && byte_at(block, at + 3) == 0x06) {
      return string_value(block.subspan(at + 4));
    }
  }
  return std::nullopt;
}

bool check_structure_name(const VendorIo& io, const db::CellDef& def, ByteSource& source, std::int64_t start) {
  const std::optional<std::vector<std::byte>> block = bytes_before(source, start, kRecordMax);
  if (!block) {
    io.report(codes::kVendorCheck, "Calma output error:  Can't read cell from vendor GDS.  Using magic's internal definition");
    return false;
  }
  const std::optional<std::string> name = strname_ending(*block);
  if (!name) {
    fallback(io, "Calma output error:  Structure name not found ending at GDS file position " + std::to_string(start));
    return false;
  }
  if (*name != def.name()) {
    io.report(codes::kVendorName, "Calma output warning:  Structure definition has name " + *name +
                                      " but cell definition has name " + def.name() +
                                      ".\nThe structure definition will be given the cell name.");
  }
  return true;
}

// The BGNSTR header an old-style GDS_BEGIN points at.
bool check_old_style(const VendorIo& io, ByteSource& source, std::int64_t start) {
  std::array<std::byte, 4> header{};
  diag::Outcome<std::size_t> got = source.seek(static_cast<std::uint64_t>(start)).ok()
                                       ? read_up_to(source, header)
                                       : diag::Outcome<std::size_t>{std::size_t{0}};
  if (!got.ok() || got.value() != 4 || byte_at(header, 2) != 0x05 || byte_at(header, 3) != 0x02) {
    fallback(io, "Calma output error:  Structure definition not found at GDS file position " + std::to_string(start));
    return false;
  }
  return true;
}

// The bytes of [start, end): a view of a memory source, else read into
// `owned`. Shorter than the span when the stream ends early, empty when it
// cannot be read.
struct Body {
  std::vector<std::byte> owned;
  std::span<const std::byte> bytes;
};

void read_body(ByteSource& source, const CopySpan& span, Body& body) {
  if (!source.seek(static_cast<std::uint64_t>(span.start)).ok()) {
    return;
  }
  while (body.owned.size() < span.size()) {
    const std::size_t at = body.owned.size();
    const std::size_t want = std::min<std::uint64_t>(kChunk, span.size() - at);  // <= kChunk
    body.owned.resize(at + want);
    diag::Outcome<std::size_t> got = read_up_to(source, std::span<std::byte>{body.owned}.subspan(at, want));
    if (!got.ok()) {
      body.owned.clear();
      return;
    }
    body.owned.resize(at + got.value());
    if (got.value() < want) {
      return;
    }
  }
}

void load_body(ByteSource& source, const CopySpan& span, Body& body) {
  if (const auto* memory = dynamic_cast<const MemorySource*>(&source)) {
    const std::span<const std::byte> all = memory->bytes();
    const std::size_t start = std::min<std::uint64_t>(static_cast<std::uint64_t>(span.start), all.size());
    body.bytes = all.subspan(start, std::min<std::uint64_t>(span.size(), all.size() - start));
    return;
  }
  read_body(source, span, body);
  body.bytes = body.owned;
}

bool check_content(const VendorIo& io, const CopySpan& span, std::span<const std::byte> bytes) {
  if (bytes.size() != span.size()) {
    io.report(codes::kVendorCheck,
              "Calma output error:  Can't read cell from vendor GDS.  Using magic's internal definition\nSize of data "
              "requested: " +
                  std::to_string(span.size()) + "Length of data read: " + std::to_string(bytes.size()));
    return false;
  }
  const std::size_t n = bytes.size();
  const std::array<std::uint8_t, 4> tail{byte_at(bytes, n - 4), byte_at(bytes, n - 3), byte_at(bytes, n - 2),
                                         byte_at(bytes, n - 1)};
  if (tail != std::array<std::uint8_t, 4>{0x00, 0x04, 0x07, 0x00}) {
    fallback(io, "Calma output error:  Structure end definition not found at GDS file position " +
                     std::to_string(span.end));
    return false;
  }
  return true;
}

// The checks before the structure's bytes are read: the reference and the
// structure header.
bool sane_header(const VendorIo& io, const db::CellDef& def, ByteSource& source, const CopySpan& span) {
  if (span.start < 0 || span.end < span.start || span.end - span.start < 4) {
    io.report(codes::kVendorCheck, "Calma output error:  Bad vendor GDS file reference!");
    return false;
  }
  return span.old_style ? check_old_style(io, source, span.start) : check_structure_name(io, def, source, span.start);
}

// A cell's use cells, once each, in search order.
std::vector<const db::CellDef*> use_cells(const VendorIo& io, const db::CellDef& def) {
  std::vector<const db::CellDef*> out;
  std::unordered_set<const db::CellDef*> seen;
  for (const db::CellUse* use : db::uses_in_search_order(def, io.prepared.compat)) {
    if (use->def != nullptr && seen.insert(use->def).second) {
      out.push_back(use->def);
    }
  }
  return out;
}

// The children whose structures the copied SNAMEs may name: each use's
// cell and, for a magnified copy, its GDS_MAG_SOURCE cell, once each, in
// the order of their first use (the first child in search order wins a
// name either way). The use cells come from the traversal of the children
// when it ran.
std::vector<const db::CellDef*> referenced_children(const VendorIo& io, const db::CellDef& def) {
  const auto recorded = io.used_children.find(&def);
  const std::vector<const db::CellDef*> used =
      recorded != io.used_children.end() ? recorded->second : use_cells(io, def);
  std::vector<const db::CellDef*> out;
  std::unordered_set<const db::CellDef*> listed;
  const auto add = [&](const db::CellDef* child) {
    if (listed.insert(child).second) {
      out.push_back(child);
    }
  };
  for (const db::CellDef* child : used) {
    add(child);
    const db::PropertyValue* source = child->properties().find("GDS_MAG_SOURCE");
    const auto* name = source != nullptr ? std::get_if<std::string>(source) : nullptr;
    if (name != nullptr) {
      if (const db::CellDef* original = io.prepared.editor->cells.find(*name)) {
        add(original);
      }
    }
  }
  return out;
}

// The STRNAME after the BGNSTR an old-style GDS_BEGIN points at.
std::optional<std::string> strname_after_bgnstr(ByteSource& source, std::int64_t start) {
  if (start < 0 || !source.seek(static_cast<std::uint64_t>(start)).ok()) {
    return std::nullopt;
  }
  RecordReader reader(source);
  for (const RecordType expected : {RecordType::bgnstr, RecordType::strname}) {
    diag::Outcome<std::optional<Record>> next = reader.next();
    if (!next.ok() || !next.value() || next.value()->type != static_cast<std::uint8_t>(expected)) {
      return std::nullopt;
    }
    if (expected == RecordType::strname) {
      return string_value(next.value()->data);
    }
  }
  return std::nullopt;
}

// A vendor cell's structure name in its GDS_FILE: the STRNAME ending at
// GDS_START (a short window first, then the record maximum) or following
// GDS_BEGIN's BGNSTR. A cell renamed in Hefesto (`gds unique`, `cellname
// rename`) keeps it there, so no property records it (Q-MASK-216 OFF, user
// decision of 2026-11-16).
std::optional<std::string> read_original_name(VendorIo& io, const db::CellDef& child) {
  const auto* file = std::get_if<std::string>(child.properties().find("GDS_FILE"));
  const CopySpan span = copy_span(child);
  if (file == nullptr || (!span.old_style && child.properties().find("GDS_START") == nullptr)) {
    return std::nullopt;
  }
  std::optional<VendorFile> opened = open_vendor_gds(io, child, *file);
  if (!opened) {
    return std::nullopt;
  }
  if (span.old_style) {
    return strname_after_bgnstr(*opened->source, span.start);
  }
  for (const std::int64_t window : {std::int64_t{260}, kRecordMax}) {
    const std::optional<std::vector<std::byte>> block = bytes_before(*opened->source, span.start, window);
    if (const std::optional<std::string> name = block ? strname_ending(*block) : std::nullopt) {
      return name;
    }
  }
  return std::nullopt;
}

const std::optional<std::string>& original_name(VendorIo& io, const db::CellDef& child) {
  const auto [it, inserted] = io.original_names.try_emplace(&child);
  if (inserted) {
    it->second = read_original_name(io, child);
  }
  return it->second;
}

// The children a copied SNAME may name, looked up by the payload of their
// structure name (chosen, or the one they would get: nothing is claimed)
// and, when the copy is rewritten (magic-compat OFF), first by their
// structure name in their own vendor file and last by their cell name; the
// first child in search order wins. An old-style child's structure is
// copied with its own STRNAME, so an SNAME naming it is kept. Built once
// per copy.
class ChildNames {
 public:
  struct Match {
    const db::CellDef* child = nullptr;  // nullptr: no child has that name
    bool kept = false;                   // the SNAME already names the child's output structure
  };

  ChildNames(VendorIo& io, const ElementWriter& out, const std::vector<const db::CellDef*>& children, bool rewrite)
      : rewrite_(rewrite) {
    for (const db::CellDef* child : children) {
      const std::string written = io.names.preview(out, *child, io.id_of(*child));
      const EncodedString encoded =
          encode_string(written, out.table(), string_options(out.style(), out.settings()), out.compat());
      by_written_.emplace(string_value(encoded.data), child);
      by_cell_.emplace(child->name(), child);
      if (rewrite) {
        if (const std::optional<std::string>& original = original_name(io, *child)) {
          by_original_.emplace(*original, Match{child, copy_span(*child).old_style});
        }
      }
    }
  }

  // What the copied SNAME payload `raw` names, remembered by payload (a
  // block's SNAMEs repeat a few names). `raw` must outlive this object.
  [[nodiscard]] Match find_payload(std::span<const std::byte> raw) const {
    const std::string_view key{reinterpret_cast<const char*>(raw.data()), raw.size()};
    const auto [it, inserted] = by_payload_.try_emplace(key);
    if (inserted) {
      it->second = find(string_value(raw));
    }
    return it->second;
  }

  // What the copied `sname` names.
  [[nodiscard]] Match find(const std::string& sname) const {
    if (const auto it = by_original_.find(sname); it != by_original_.end()) {
      return it->second;
    }
    if (const auto it = by_written_.find(sname); it != by_written_.end()) {
      return Match{it->second};
    }
    if (const auto it = by_cell_.find(sname); rewrite_ && it != by_cell_.end()) {
      return Match{it->second};
    }
    return Match{};
  }

 private:
  bool rewrite_ = false;
  std::unordered_map<std::string, Match> by_original_;
  std::unordered_map<std::string, const db::CellDef*> by_written_;
  std::unordered_map<std::string, const db::CellDef*> by_cell_;
  mutable std::unordered_map<std::string_view, Match> by_payload_;
};

enum class Walk : std::uint8_t { framed, unframed, stopped };

// One record of a structure's bytes, its payload a view of them.
struct RecordView {
  std::uint8_t type = 0;
  std::uint8_t data_type = 0;
  std::span<const std::byte> data;
};

// Walks the records of `bytes` (RecordReader's framing: a length below 4
// is a bare header) to `visit` (false stops the walk); unframed when they
// do not end exactly at the end of `bytes`.
template <typename Visit>
Walk walk_records(std::span<const std::byte> bytes, Visit&& visit) {
  const auto* p = reinterpret_cast<const std::uint8_t*>(bytes.data());
  const std::size_t n = bytes.size();
  std::size_t at = 0;
  while (at < n) {
    if (n - at < 4) {
      return Walk::unframed;
    }
    const std::size_t step = std::max<std::size_t>((std::size_t{p[at]} << 8U) | p[at + 1], 4);
    if (step > n - at) {
      return Walk::unframed;
    }
    if (!visit(RecordView{p[at + 2], p[at + 3], std::span<const std::byte>{bytes.data() + at + 4, step - 4}})) {
      return Walk::stopped;
    }
    at += step;
  }
  return Walk::framed;
}

bool is_sname(const RecordView& r) {
  return r.type == static_cast<std::uint8_t>(RecordType::sname);
}

void warn_unknown_sname(const VendorIo& io, const db::CellDef& def, const std::string& sname) {
  io.report_native(codes::kVendorSname, "Warning: the copied structure of cell " + def.name() + " references \"" +
                                            sname + "\", which is not the structure name of any of its children.");
}

// The rewrite pass (Q-MASK-216 OFF): the records, each SNAME naming a
// child replaced by the child's output name.
diag::Status rewrite_snames(VendorIo& io, std::span<const std::byte> bytes, const ChildNames& children,
                            ElementWriter& out) {
  diag::Status status = diag::Done{};
  (void)walk_records(bytes, [&](const RecordView& r) {
    const auto type = static_cast<RecordType>(r.type);
    const ChildNames::Match match = is_sname(r) ? children.find_payload(r.data) : ChildNames::Match{};
    const db::CellDef* child = match.kept ? nullptr : match.child;
    status = child != nullptr ? out.string_record(type, io.names.name_of(out, *child, io.id_of(*child)))
                              : io.records.write(type, static_cast<DataType>(r.data_type), r.data);
    return status.ok();
  });
  return status;
}

diag::Status copy_raw(VendorIo& io, std::span<const std::byte> bytes) {
  if (diag::Status s = io.records.flush(); !s.ok()) {
    return s;
  }
  return io.raw.write(bytes);
}

// Q-MASK-216: with magic-compat ON the copy is verbatim, with a warning
// for each SNAME that names none of the children's structures; with it OFF
// each SNAME naming a child is rewritten to the child's output name. The
// records must frame [start, end), else the bytes are copied as they are,
// without warnings. ON checks the framing and the SNAMEs in one walk (the
// warnings wait for the framing); OFF walks once for the framing, once for
// the warnings and once for the copy.
diag::Status copy_body(VendorIo& io, const db::CellDef& def, std::span<const std::byte> bytes, ElementWriter& out) {
  if (io.prepared.compat.magic_compat) {
    const ChildNames children(io, out, referenced_children(io, def), false);
    std::vector<std::string> unknown;
    const Walk walk = walk_records(bytes, [&](const RecordView& r) {
      if (is_sname(r) && children.find_payload(r.data).child == nullptr) {
        unknown.push_back(string_value(r.data));
      }
      return true;
    });
    if (walk == Walk::framed) {
      for (const std::string& sname : unknown) {
        warn_unknown_sname(io, def, sname);
      }
    }
    return copy_raw(io, bytes);
  }
  if (walk_records(bytes, [](const RecordView&) { return true; }) != Walk::framed) {
    return copy_raw(io, bytes);
  }
  const ChildNames children(io, out, referenced_children(io, def), true);
  (void)walk_records(bytes, [&](const RecordView& r) {
    if (is_sname(r) && children.find_payload(r.data).child == nullptr) {
      warn_unknown_sname(io, def, string_value(r.data));
    }
    return true;
  });
  return rewrite_snames(io, bytes, children, out);
}

}  // namespace

platform::FileSystem& VendorIo::files() const {
  static platform::LocalFileSystem local;
  return prepared.options.files != nullptr ? *prepared.options.files : local;
}

StructureContext VendorIo::context(const db::CellDef& def) const {
  const tech::Technology* technology = prepared.editor != nullptr ? prepared.editor->technology.get() : nullptr;
  return StructureContext{&def, prepared.style.get(), &prepared.options.settings, prepared.compat, {}, technology};
}

void VendorIo::report(std::string_view code, std::string text) const {
  sink.emit(diag::make(code, std::move(text)));
}

void VendorIo::report_native(std::string_view code, std::string text) const {
  sink.emit(diag::make_native(code, std::move(text)));
}

std::optional<VendorFile> open_vendor_gds(VendorIo& io, const db::CellDef& def, const std::string& name) {
  const std::optional<platform::Path> path = find_vendor_path(io, def, name);
  if (!path) {
    return std::nullopt;
  }
  const auto known = std::find_if(io.opened.begin(), io.opened.end(), [&](const auto& f) { return f.first == *path; });
  if (known != io.opened.end()) {
    std::rotate(io.opened.begin(), known, known + 1);  // most recent first
    if (io.opened.front().second->seek(0).ok()) {
      return VendorFile{*path, io.opened.front().second};
    }
    io.opened.erase(io.opened.begin());
  }
  diag::Outcome<std::unique_ptr<ByteSource>> source = open_source(io.files(), *path);
  if (!source.ok()) {
    return std::nullopt;
  }
  std::shared_ptr<ByteSource> shared = std::move(source.value());
  io.opened.emplace(io.opened.begin(), *path, shared);
  if (io.opened.size() > kOpenedFiles) {
    io.opened.pop_back();
  }
  return VendorFile{*path, std::move(shared)};
}

CopyResult copy_vendor_structure(VendorIo& io, const db::CellDef& def, ByteSource& source) {
  const CopySpan span = copy_span(def);
  if (oasis_units_refused(io, def, source) || !sane_header(io, def, source, span)) {
    return CopyResult::fallback;
  }
  Body body;
  load_body(source, span, body);
  if (!check_content(io, span, body.bytes)) {
    return CopyResult::fallback;
  }
  ElementWriter out(io.records, io.context(def), &io.sink);
  if (!span.old_style) {
    const GdsSettings& settings = io.prepared.options.settings;
    const std::array<std::int16_t, 12> dates = structure_dates(settings.datestamp.value_or(def.timestamp()), io.now,
                                                               io.prepared.compat, io.prepared.options.time_zone);
    if (diag::Status s = io.records.write_int2(RecordType::bgnstr, dates); !s.ok()) {
      io.error = s;
      return CopyResult::failed;
    }
    if (diag::Status s = io.names.write(out, RecordType::strname, def, io.id_of(def)); !s.ok()) {
      io.error = s;
      return CopyResult::failed;
    }
  }
  if (diag::Status s = copy_body(io, def, body.bytes, out); !s.ok()) {
    io.report(codes::kVendorWrite,
              "Calma output error:  Failed to write cell \"" + def.name() + "\" from vendor GDS.  Output is invalid!");
    if (s.error().code != codes::kVendorWrite) {
      io.error = s;  // the output stream failed
    }
    return CopyResult::failed;
  }
  return CopyResult::copied;
}

}  // namespace hefesto::gds::detail
