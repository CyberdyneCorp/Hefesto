// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/read.hpp"

#include <cstdint>
#include <fstream>
#include <system_error>

namespace hefesto::tapeout::shuttle {

std::optional<std::string> read_whole_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::error_code ec;
  const std::uintmax_t size = std::filesystem::file_size(path, ec);
  if (!in || ec) {
    return std::nullopt;
  }
  std::string bytes(static_cast<std::size_t>(size), '\0');
  in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  if (static_cast<std::uintmax_t>(in.gcount()) != size) {
    return std::nullopt;
  }
  return bytes;
}

}  // namespace hefesto::tapeout::shuttle
