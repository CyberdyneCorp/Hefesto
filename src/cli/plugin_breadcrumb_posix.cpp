// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash breadcrumb file (plugin_breadcrumb_posix.hpp).
// Owner: FAULT (m13-plugins design D3, D15).

#include "plugin_breadcrumb_posix.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "hefesto/ops/state.hpp"

namespace hefesto::cli {

namespace {

constexpr auto kBytes = static_cast<off_t>(plugin::kBreadcrumbBytes);

std::string reason(std::string_view what, const std::filesystem::path& path) {
  return std::string{what} + " " + path.string() + ": " + std::strerror(errno);  // NOLINT(concurrency-mt-unsafe)
}

}  // namespace

std::filesystem::path breadcrumb_path() {
  return ops::state_dir() / "plugins" / "breadcrumb";
}

PosixBreadcrumbStore::Opened PosixBreadcrumbStore::open(const std::filesystem::path& path) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  Opened opened;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) {
    opened.error = reason("cannot open", path);
    return opened;
  }
  if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    opened.busy = errno == EWOULDBLOCK;
    opened.error = reason("cannot lock", path);
    ::close(fd);
    return opened;
  }
  struct stat info {};
  if (::fstat(fd, &info) != 0 || (info.st_size != kBytes && ::ftruncate(fd, kBytes) != 0)) {
    opened.error = reason("cannot size", path);
    ::close(fd);
    return opened;
  }
  void* base = ::mmap(nullptr, plugin::kBreadcrumbBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (base == MAP_FAILED) {  // NOLINT(cppcoreguidelines-pro-type-cstyle-cast,performance-no-int-to-ptr)
    opened.error = reason("cannot map", path);
    ::close(fd);
    return opened;
  }
  opened.store.reset(new PosixBreadcrumbStore(static_cast<std::byte*>(base), fd));
  return opened;
}

std::unique_ptr<plugin::MemoryBreadcrumbStore> PosixBreadcrumbStore::read(const std::filesystem::path& path) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    return nullptr;
  }
  auto store = std::make_unique<plugin::MemoryBreadcrumbStore>();
  const std::span<std::byte> bytes = store->bytes();
  struct stat info {};
  const bool readable = ::flock(fd, LOCK_SH | LOCK_NB) == 0 && ::fstat(fd, &info) == 0 && info.st_size == kBytes &&
                        ::pread(fd, bytes.data(), bytes.size(), 0) == static_cast<ssize_t>(bytes.size());
  ::close(fd);
  return readable ? std::move(store) : nullptr;
}

PosixBreadcrumbStore::~PosixBreadcrumbStore() {
  (void)::msync(base_, plugin::kBreadcrumbBytes, MS_ASYNC);
  (void)::munmap(base_, plugin::kBreadcrumbBytes);
  ::close(fd_);  // releases the lock
}

}  // namespace hefesto::cli
