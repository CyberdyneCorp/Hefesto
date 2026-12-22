// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Headless scratch mode (agent-mcp-server "Scratch-session isolation").

#include "hefesto/mcp/scratch/redirecting_file_system.hpp"

#include <algorithm>
#include <string>
#include <system_error>

namespace hefesto::mcp::scratch {

namespace {

using platform::Path;

Path absolute_normal(const Path& path) {
  std::error_code ec;
  const Path absolute = path.is_absolute() ? path : std::filesystem::absolute(path, ec);
  return (ec ? path : absolute).lexically_normal();
}

// `path` relative to `base` when it lies under it (both normalized), with no
// `..` component; nullopt otherwise.
std::optional<Path> relative_under(const Path& path, const Path& base) {
  const Path rel = path.lexically_relative(base);
  if (rel.empty() || *rel.begin() == "..") {
    return std::nullopt;
  }
  return rel == "." ? Path{} : rel;
}

bool is_safe_char(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
         c == '-';
}

}  // namespace

Path scratch_root(const Path& project, std::string_view session) {
  return project / ".hefesto" / "mcp" / "scratch" / Path{std::string{session}};
}

Path scratch_path(const Path& project, std::string_view session, const Path& rel) {
  return scratch_root(project, session) / rel;
}

bool valid_session_id(std::string_view session) noexcept {
  return !session.empty() && session.size() <= 64 && session != "." && session != ".." &&
         std::all_of(session.begin(), session.end(), is_safe_char);
}

RedirectingFileSystem::RedirectingFileSystem(platform::FileSystem& base, const Path& project,
                                             std::string_view session)
    : base_(base), project_(absolute_normal(project)), root_(scratch_root(project_, session)) {}

std::optional<Path> RedirectingFileSystem::redirect(const Path& path) const {
  const Path normal = absolute_normal(path);
  if (relative_under(normal, root_)) {
    return std::nullopt;  // already in the scratch folder
  }
  const auto rel = relative_under(normal, project_);
  if (!rel) {
    return std::nullopt;
  }
  return rel->empty() ? root_ : root_ / *rel;
}

Path RedirectingFileSystem::read_path(const Path& path) {
  const auto copy = redirect(path);
  if (!copy) {
    return path;
  }
  // A project file removed or moved in this session is hidden: the scratch
  // path (absent) answers for it.
  return base_.exists(*copy) || is_hidden(*copy) ? *copy : path;
}

bool RedirectingFileSystem::is_hidden(const Path& copy) const {
  const std::scoped_lock lock{mutex_};
  return hidden_.contains(copy);
}

void RedirectingFileSystem::set_hidden(const Path& copy, bool hidden) {
  const std::scoped_lock lock{mutex_};
  if (hidden) {
    hidden_.insert(copy);
  } else {
    hidden_.erase(copy);
  }
}

diag::Outcome<Path> RedirectingFileSystem::write_path(const Path& path) {
  const auto copy = redirect(path);
  if (!copy) {
    return path;
  }
  if (auto made = base_.create_directories(copy->parent_path()); !made) {
    return made.error();
  }
  set_hidden(*copy, false);
  return *copy;
}

diag::Outcome<std::string> RedirectingFileSystem::read(const Path& path) {
  return base_.read(read_path(path));
}

diag::Outcome<std::string> RedirectingFileSystem::read_at_most(const Path& path, std::size_t max_bytes) {
  return base_.read_at_most(read_path(path), max_bytes);
}

diag::Outcome<std::size_t> RedirectingFileSystem::read_range(const Path& path, std::uint64_t offset,
                                                             std::span<std::byte> out) {
  return base_.read_range(read_path(path), offset, out);
}

platform::StreamRead RedirectingFileSystem::read_stream(const Path& path) {
  return base_.read_stream(read_path(path));
}

diag::Status RedirectingFileSystem::write_atomic(const Path& path, std::string_view data) {
  auto target = write_path(path);
  if (!target) {
    return target.error();
  }
  return base_.write_atomic(target.value(), data);
}

diag::Status RedirectingFileSystem::write_atomic_stream(const Path& path, const platform::ChunkProducer& produce) {
  auto target = write_path(path);
  if (!target) {
    return target.error();
  }
  return base_.write_atomic_stream(target.value(), produce);
}

diag::Status RedirectingFileSystem::append(const Path& path, std::string_view data) {
  // Appending to a visible project file appends to its scratch copy, which
  // starts as the project file's content.
  const bool copy_first = redirect(path) && read_path(path) == path && base_.exists(path);
  auto target = write_path(path);
  if (!target) {
    return target.error();
  }
  if (copy_first) {
    auto original = base_.read(path);
    if (!original) {
      return original.error();
    }
    if (auto copied = base_.write_atomic(target.value(), original.value()); !copied) {
      return copied;
    }
  }
  return base_.append(target.value(), data);
}

bool RedirectingFileSystem::exists(const Path& path) {
  return base_.exists(read_path(path));
}

diag::Outcome<std::uint64_t> RedirectingFileSystem::size(const Path& path) {
  return base_.size(read_path(path));
}

diag::Outcome<std::vector<Path>> RedirectingFileSystem::list(const Path& directory) {
  auto listed = base_.list(directory);
  const auto copy = redirect(directory);
  if (!copy || !base_.exists(*copy)) {
    return listed;
  }
  auto scratch = base_.list(*copy);
  if (!scratch) {
    return listed;
  }
  std::vector<Path> out;
  if (listed) {
    for (const auto& entry : listed.value()) {
      if (exists(entry)) {  // not hidden
        out.push_back(entry);
      }
    }
  }
  for (const auto& entry : scratch.value()) {
    out.push_back(directory / entry.filename());
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

diag::Status RedirectingFileSystem::create_directories(const Path& directory) {
  const auto copy = redirect(directory);
  return base_.create_directories(copy.value_or(directory));
}

diag::Status RedirectingFileSystem::rename(const Path& from, const Path& to) {
  auto target = write_path(to);
  if (!target) {
    return target.error();
  }
  const Path source = read_path(from);
  const auto from_copy = redirect(from);
  if (source == from && from_copy) {
    // A project file is never moved: its content is copied to the scratch
    // target and the file is hidden from this session.
    auto text = base_.read(from);
    if (!text) {
      return text.error();
    }
    diag::Status copied = base_.write_atomic(target.value(), text.value());
    if (copied) {
      set_hidden(*from_copy, true);
    }
    return copied;
  }
  diag::Status moved = base_.rename(source, target.value());
  if (moved && from_copy) {
    set_hidden(*from_copy, true);
  }
  return moved;
}

diag::Status RedirectingFileSystem::remove(const Path& path) {
  // Only the scratch copy is ever removed; the project file stays on disk
  // and is hidden from this session.
  const auto copy = redirect(path);
  if (!copy) {
    return base_.remove(path);
  }
  diag::Status removed = base_.remove(*copy);
  if (removed) {
    set_hidden(*copy, true);
  }
  return removed;
}

std::optional<std::filesystem::file_time_type> RedirectingFileSystem::modified_time(const Path& path) {
  return base_.modified_time(read_path(path));
}

}  // namespace hefesto::mcp::scratch
