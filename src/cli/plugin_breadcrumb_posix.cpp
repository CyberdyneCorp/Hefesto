// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash breadcrumb file (plugin_breadcrumb_posix.hpp).
// Owner: FAULT (m13-plugins design D3, D15).

#include "plugin_breadcrumb_posix.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <fstream>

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

std::unique_ptr<PosixBreadcrumbStore> PosixBreadcrumbStore::open(const std::filesystem::path& path,
                                                                 std::string& error) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) {
    error = reason("cannot open", path);
    return nullptr;
  }
  struct stat info {};
  if (::fstat(fd, &info) != 0 || (info.st_size != kBytes && ::ftruncate(fd, kBytes) != 0)) {
    error = reason("cannot size", path);
    ::close(fd);
    return nullptr;
  }
  void* base = ::mmap(nullptr, plugin::kBreadcrumbBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  ::close(fd);  // the mapping keeps the file
  if (base == MAP_FAILED) {  // NOLINT(cppcoreguidelines-pro-type-cstyle-cast,performance-no-int-to-ptr)
    error = reason("cannot map", path);
    return nullptr;
  }
  return std::unique_ptr<PosixBreadcrumbStore>(new PosixBreadcrumbStore(static_cast<std::byte*>(base)));
}

std::unique_ptr<plugin::MemoryBreadcrumbStore> PosixBreadcrumbStore::read(const std::filesystem::path& path) {
  std::error_code ec;
  if (std::filesystem::file_size(path, ec) != plugin::kBreadcrumbBytes || ec) {
    return nullptr;
  }
  std::ifstream in(path, std::ios::binary);
  auto store = std::make_unique<plugin::MemoryBreadcrumbStore>();
  const std::span<std::byte> bytes = store->bytes();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bytes of the file
  in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return in ? std::move(store) : nullptr;
}

PosixBreadcrumbStore::~PosixBreadcrumbStore() {
  (void)::msync(base_, plugin::kBreadcrumbBytes, MS_ASYNC);
  (void)::munmap(base_, plugin::kBreadcrumbBytes);
}

}  // namespace hefesto::cli
