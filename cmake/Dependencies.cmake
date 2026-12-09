# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Third-party dependencies, each pinned to an exact version or commit
# (capability hefesto-build-and-distribution, requirement "Dependency policy").
#
# Offline rebuild: once a configure has populated FETCHCONTENT_BASE_DIR
# (the presets use .cache/deps/<preset>), reconfigure with
#   -DFETCHCONTENT_FULLY_DISCONNECTED=ON
# and no network access is attempted.
#
# Targets provided:
#   hefesto::zlib                   zlib v1.3.1, static, built from its sources
#   nlohmann_json::nlohmann_json    nlohmann/json v3.11.3, header-only
#   hefesto::zstd                   Zstandard v1.5.6 decoder, static (PDK .tar.zst assets)
#   hefesto::curl                   libcurl 8.23.0, static, HTTPS with the system OpenSSL
#                                   (Linux only; macOS uses URLSession, hefesto-licensing D-13)
#   Catch2::Catch2WithMain          Catch2 v3.7.1             (HEFESTO_BUILD_TESTS)
#   raven::raven                    Raven v0.3.0              (HEFESTO_BUILD_DESKTOP; desktop shell only)
#   hefesto::cgltf                  cgltf v1.15, header-only (glTF writer of view3d/export)
#   hefesto::sodium                 libsodium 1.0.22, static (Linux only; src/platform_crypto)
#
# When adding a dependency, also add its notice to THIRD_PARTY_NOTICES.md
# (capability hefesto-licensing).

include(FetchContent)

# Never re-check pinned sources for updates: the pins below are immutable.
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Do not update populated dependencies")

# Content fetched for its sources only: its own CMakeLists.txt is not run.
# (zlib 1.3.1 and nlohmann/json 3.11.3 declare cmake_minimum_required < 3.5,
# which CMake 4 rejects, and zlib's build adds a shared library and examples.)
set(_hefesto_no_cmake SOURCE_SUBDIR hefesto-sources-only)

# --- zlib v1.3.1 (zlib license) -------------------------------------------
FetchContent_Declare(hefesto_zlib
  URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
  URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  ${_hefesto_no_cmake})

# --- nlohmann/json v3.11.3 (MIT) ------------------------------------------
FetchContent_Declare(hefesto_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  ${_hefesto_no_cmake})

# --- Zstandard v1.5.6 (BSD-3-Clause), decoder only ------------------------
# PDK release assets are .tar.zst (design D9). Only the streaming decoder is
# built, so PDK unpacking can stop at its size bound while decoding.
FetchContent_Declare(hefesto_zstd
  URL https://github.com/facebook/zstd/releases/download/v1.5.6/zstd-1.5.6.tar.gz
  URL_HASH SHA256=8c29e06cf42aacc1eafc4077ae2ec6c6fcb96a626157e0593d5e82a34fd403c1
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  ${_hefesto_no_cmake})

# --- libcurl 8.23.0 (curl license, MIT-style), Linux only ----------------
# The HTTPS client of src/platform_net on Linux (hefesto-licensing D-13);
# Apple platforms use URLSession and must not contain libcurl. Built static
# with HTTP(S) only, TLS from the system OpenSSL 3 (libssl-dev) and the
# system trust store (CA bundle found at configure time, OpenSSL's default
# paths as fallback).
FetchContent_Declare(hefesto_curl
  URL https://github.com/curl/curl/releases/download/curl-8_23_0/curl-8.23.0.tar.xz
  URL_HASH SHA256=8dadd7d2536a314f982ad05a651b713f426bf7d02cc2c76cffb9796f2218e6c5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SYSTEM)

# --- Catch2 v3.7.1 (BSL-1.0), tests only ----------------------------------
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG fa43b77429ba76c462b1898d6cd2f2d7a9416b14 # v3.7.1
  GIT_PROGRESS FALSE)

# --- Raven v0.3.0 (Apache-2.0), desktop shell only ------------------------
# Patches carried on top of the pin (third_party/patches/raven/, listed in
# THIRD_PARTY_NOTICES.md):
#   0001-cocoa-a11y-expanded-only-when-expandable.patch
#     The Cocoa accessibility element answered the expanded attribute for
#     every node, so VoiceOver announced every button and tab as "collapsed"
#     (macOS sign-off of 2026-12-04); AT-SPI already limits it to expandable
#     nodes. Still needed at v0.3.0. Drop it when the pin contains an upstream fix.
#   0002-cocoa-wake-event-autorelease-pool.patch
#     Backport of Raven 824be7d0 (in v0.3.1): the wake-up NSEvent the render
#     thread posts after every frame was autoreleased on a thread with no
#     pool, so about 0.7 KB leaked per frame. Drop it with a pin >= v0.3.1.
# Raven v0.3.0 notes for Hefesto (docs/decisions/raven-go-no-go.md, "Pin bump
# to v0.3.0"): R_BACKEND_DEFAULT is Metal on macOS when compiled in, so Metal
# is left out below; Raven Script and the PDF, Chart, MapView and Carousel
# widgets are always compiled in and add no dependency.
cmake_path(SET _raven_patch_dir NORMALIZE "${CMAKE_CURRENT_LIST_DIR}/../third_party/patches/raven")
set(_raven_patches "${_raven_patch_dir}/0001-cocoa-a11y-expanded-only-when-expandable.patch|${_raven_patch_dir}/0002-cocoa-wake-event-autorelease-pool.patch")
set(_raven_apply_patches "${CMAKE_COMMAND}" "-DPATCHES=${_raven_patches}")
set(_raven_apply_script -P "${CMAKE_CURRENT_LIST_DIR}/ApplyPatches.cmake")
FetchContent_Declare(raven
  GIT_REPOSITORY https://github.com/oscar-soirey/Raven.git
  GIT_TAG c34466db536219f5ed0e026c4286a1ce27887b57 # v0.3.0
  GIT_PROGRESS FALSE
  PATCH_COMMAND ${_raven_apply_patches} -DSOURCE_DIR=<SOURCE_DIR> ${_raven_apply_script})

FetchContent_MakeAvailable(hefesto_zlib hefesto_json hefesto_zstd)

# zlib: static library from the release sources, no zlib CMake involved.
set(_hefesto_zlib_sources
  adler32.c compress.c crc32.c deflate.c gzclose.c gzlib.c gzread.c gzwrite.c
  infback.c inffast.c inflate.c inftrees.c trees.c uncompr.c zutil.c)
list(TRANSFORM _hefesto_zlib_sources PREPEND "${hefesto_zlib_SOURCE_DIR}/")
add_library(hefesto_zlib STATIC ${_hefesto_zlib_sources})
add_library(hefesto::zlib ALIAS hefesto_zlib)
target_include_directories(hefesto_zlib SYSTEM PUBLIC "$<BUILD_INTERFACE:${hefesto_zlib_SOURCE_DIR}>")
if(NOT WIN32)
  target_compile_definitions(hefesto_zlib PUBLIC Z_HAVE_UNISTD_H)
endif()
set_target_properties(hefesto_zlib PROPERTIES POSITION_INDEPENDENT_CODE ON C_EXTENSIONS ON)
# Third-party code: silence its warnings (Xcode enables extra ones by default).
if(NOT MSVC)
  target_compile_options(hefesto_zlib PRIVATE -w)
endif()

# zstd: static decoder library from the release sources (no zstd CMake, no
# assembly, no legacy formats, no threads).
set(_hefesto_zstd_sources
  common/debug.c common/entropy_common.c common/error_private.c common/fse_decompress.c
  common/pool.c common/threading.c common/xxhash.c common/zstd_common.c
  decompress/huf_decompress.c decompress/zstd_ddict.c decompress/zstd_decompress.c
  decompress/zstd_decompress_block.c)
list(TRANSFORM _hefesto_zstd_sources PREPEND "${hefesto_zstd_SOURCE_DIR}/lib/")
add_library(hefesto_zstd STATIC ${_hefesto_zstd_sources})
add_library(hefesto::zstd ALIAS hefesto_zstd)
target_include_directories(hefesto_zstd SYSTEM PUBLIC "$<BUILD_INTERFACE:${hefesto_zstd_SOURCE_DIR}/lib>")
target_compile_definitions(hefesto_zstd PRIVATE ZSTD_DISABLE_ASM=1 ZSTD_LEGACY_SUPPORT=0)
set_target_properties(hefesto_zstd PROPERTIES POSITION_INDEPENDENT_CODE ON C_EXTENSIONS ON)
if(NOT MSVC)
  target_compile_options(hefesto_zstd PRIVATE -w)
endif()

# nlohmann/json: header-only interface target with the upstream name.
add_library(hefesto_json INTERFACE)
add_library(nlohmann_json::nlohmann_json ALIAS hefesto_json)
target_include_directories(hefesto_json SYSTEM INTERFACE "$<BUILD_INTERFACE:${hefesto_json_SOURCE_DIR}/include>")
target_compile_features(hefesto_json INTERFACE cxx_std_20)

# libcurl: its own CMake build, configured in a block so its options do not
# leak into the rest of the project.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  block()
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_STATIC_LIBS ON)
    set(BUILD_CURL_EXE OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_LIBCURL_DOCS OFF)
    set(BUILD_MISC_DOCS OFF)
    set(ENABLE_CURL_MANUAL OFF)
    set(CURL_DISABLE_INSTALL ON)
    set(CURL_ENABLE_EXPORT_TARGET OFF)
    set(PICKY_COMPILER OFF)
    set(CURL_DISABLE_DICT ON)
    set(CURL_DISABLE_FILE ON)
    set(CURL_DISABLE_FTP ON)
    set(CURL_DISABLE_GOPHER ON)
    set(CURL_DISABLE_IMAP ON)
    set(CURL_DISABLE_LDAP ON)
    set(CURL_DISABLE_LDAPS ON)
    set(CURL_DISABLE_MQTT ON)
    set(CURL_DISABLE_POP3 ON)
    set(CURL_DISABLE_RTSP ON)
    set(CURL_DISABLE_SMTP ON)
    set(CURL_DISABLE_TELNET ON)
    set(CURL_DISABLE_TFTP ON)
    set(CURL_DISABLE_IPFS ON)
    set(CURL_DISABLE_COOKIES ON)
    set(CURL_DISABLE_ALTSVC ON)
    set(CURL_DISABLE_HSTS ON)
    set(CURL_DISABLE_NETRC ON)
    set(CURL_DISABLE_WEBSOCKETS ON)
    set(CURL_USE_OPENSSL ON)
    set(CURL_CA_FALLBACK ON)
    set(CURL_ZLIB OFF)
    set(CURL_BROTLI OFF)
    set(CURL_ZSTD OFF)
    set(USE_NGHTTP2 OFF)
    set(USE_LIBIDN2 OFF)
    set(CURL_USE_LIBPSL OFF)
    set(CURL_USE_LIBSSH2 OFF)
    set(CURL_USE_LIBSSH OFF)
    set(CURL_USE_GSSAPI OFF)
    set(ENABLE_ARES OFF)
    FetchContent_MakeAvailable(hefesto_curl)
  endblock()
  add_library(hefesto::curl ALIAS libcurl_static)
endif()

if(HEFESTO_BUILD_TESTS AND NOT HEFESTO_IS_IOS)
  set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(Catch2)
  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

if(HEFESTO_BUILD_DESKTOP)
  set(RAVEN_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(RAVEN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(RAVEN_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(RAVEN_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(RAVEN_BUILD_WEB OFF CACHE BOOL "" FORCE)
  # v0.3.0 builds the SDK installer only on request; keep it off explicitly.
  set(RAVEN_BUILD_INSTALLER OFF CACHE BOOL "" FORCE)
  set(RAVEN_BACKEND_VULKAN ON CACHE BOOL "" FORCE)
  # Since v0.3.0, R_BACKEND_DEFAULT picks Metal on macOS when it is compiled in.
  # Hefesto renders the canvas through Vulkan (MoltenVK on macOS) and asks for
  # R_BACKEND_VULKAN itself (raven_ui.cpp); leaving Metal out of the build keeps
  # a default-backend window from silently changing renderer.
  set(RAVEN_BACKEND_METAL OFF CACHE BOOL "" FORCE)
  # Use the Vulkan SDK that enabled the desktop build; never download headers.
  set(RAVEN_FETCH_VULKAN_HEADERS OFF CACHE BOOL "" FORCE)
  set(RAVEN_REBUILD_SHADERS OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(raven)
  # Also on a deps cache populated before a patch was added (ApplyPatches.cmake
  # skips a patch that is already applied).
  execute_process(COMMAND ${_raven_apply_patches} "-DSOURCE_DIR=${raven_SOURCE_DIR}" ${_raven_apply_script}
                  COMMAND_ERROR_IS_FATAL ANY)
endif()

# --- cgltf v1.15 (MIT), header-only ---------------------------------------
# The glTF 2.0 writer of view3d/export (hefesto-3d-visualization "3D export",
# hefesto-licensing D-13; M10 design D14). The implementation is compiled
# once, in src/core/src/view3d/export/cgltf_impl.cpp; the export tests read
# the files back with cgltf_parse and cgltf_validate.
FetchContent_Declare(hefesto_cgltf
  GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
  GIT_TAG 360db1a95480fe102ae9c69b27c5d101167ff5ba # v1.15
  GIT_PROGRESS FALSE
  ${_hefesto_no_cmake})
FetchContent_MakeAvailable(hefesto_cgltf)
add_library(hefesto_cgltf INTERFACE)
add_library(hefesto::cgltf ALIAS hefesto_cgltf)
target_include_directories(hefesto_cgltf SYSTEM INTERFACE "$<BUILD_INTERFACE:${hefesto_cgltf_SOURCE_DIR}>")

# --- libsodium 1.0.22 (ISC), Linux only -----------------------------------
# Ed25519 verification and SHA-256 of src/platform_crypto on Linux
# (Q-TAPEOUT-154; m13-operations design D7); macOS uses CryptoKit and must
# not contain libsodium. The release tarball is fetched at configure time and
# built static with its own configure script (position-independent, no
# shared library) into the build tree; hefesto::sodium is the result.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT TARGET hefesto::sodium)
  FetchContent_Declare(hefesto_sodium
    URL https://github.com/jedisct1/libsodium/releases/download/1.0.22-RELEASE/libsodium-1.0.22.tar.gz
    URL_HASH SHA256=adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    ${_hefesto_no_cmake})
  FetchContent_MakeAvailable(hefesto_sodium)
  include(ExternalProject)
  set(_hefesto_sodium_prefix "${CMAKE_BINARY_DIR}/third_party/sodium")
  set(_hefesto_sodium_lib "${_hefesto_sodium_prefix}/lib/libsodium.a")
  ExternalProject_Add(hefesto_sodium_build
    SOURCE_DIR "${hefesto_sodium_SOURCE_DIR}"
    BINARY_DIR "${CMAKE_BINARY_DIR}/third_party/sodium-build"
    INSTALL_DIR "${_hefesto_sodium_prefix}"
    CONFIGURE_COMMAND <SOURCE_DIR>/configure --prefix=<INSTALL_DIR> --libdir=<INSTALL_DIR>/lib
                      --disable-shared --enable-static --with-pic --disable-dependency-tracking
                      "CC=${CMAKE_C_COMPILER}"
    BUILD_COMMAND make -j4
    INSTALL_COMMAND make install
    BUILD_BYPRODUCTS "${_hefesto_sodium_lib}"
    UPDATE_COMMAND ""
    LOG_CONFIGURE TRUE
    LOG_BUILD TRUE
    LOG_INSTALL TRUE
    LOG_OUTPUT_ON_FAILURE TRUE)
  file(MAKE_DIRECTORY "${_hefesto_sodium_prefix}/include")
  add_library(hefesto_sodium STATIC IMPORTED GLOBAL)
  set_target_properties(hefesto_sodium PROPERTIES IMPORTED_LOCATION "${_hefesto_sodium_lib}")
  target_include_directories(hefesto_sodium SYSTEM INTERFACE "${_hefesto_sodium_prefix}/include")
  add_dependencies(hefesto_sodium hefesto_sodium_build)
  add_library(hefesto::sodium ALIAS hefesto_sodium)
endif()

# --- Packaging-only dependencies (HEFESTO_PACKAGING=ON) --------------------
# m13-operations design D17, Q-TAPEOUT-142, -143. Never part of a developer
# or test build. On Linux the packaging container provides OpenSSL 3.0 LTS
# built static (packaging/linux/Containerfile.el8, passed with
# OPENSSL_ROOT_DIR and OPENSSL_USE_STATIC_LIBS); MoltenVK is fetched by
# packaging/macos/fetch_moltenvk.sh. On macOS the Vulkan loader of the app
# bundle, libvulkan.1.dylib, is built here from pinned Vulkan-Headers and
# Vulkan-Loader sources (Apache-2.0) into <build>/third_party/vulkan
# (target hefesto_vulkan_loader; packaging/macos/make_app.sh copies it).
if(HEFESTO_PACKAGING AND APPLE AND NOT HEFESTO_IS_IOS)
  include(ExternalProject)
  set(_hefesto_vulkan_prefix "${CMAKE_BINARY_DIR}/third_party/vulkan")
  set(_hefesto_vulkan_args
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_INSTALL_PREFIX=${_hefesto_vulkan_prefix}"
    "-DCMAKE_PREFIX_PATH=${_hefesto_vulkan_prefix}"
    "-DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}"
    "-DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}")
  ExternalProject_Add(hefesto_vulkan_headers
    URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.350.1.tar.gz
    URL_HASH SHA256=6d1bb65e49520344cc0a48af3dc02e993781efff14c7ebdcb8ae9fa23ddf7e83
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    CMAKE_ARGS ${_hefesto_vulkan_args} -DVULKAN_HEADERS_ENABLE_TESTS=OFF -DVULKAN_HEADERS_ENABLE_MODULE=OFF
    UPDATE_COMMAND "")
  ExternalProject_Add(hefesto_vulkan_loader
    URL https://github.com/KhronosGroup/Vulkan-Loader/archive/refs/tags/vulkan-sdk-1.4.350.1.tar.gz
    URL_HASH SHA256=602984a71000981e25e4feb419e6cdd70b18ffe2b8004f60f591706027bca468
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    DEPENDS hefesto_vulkan_headers
    CMAKE_ARGS ${_hefesto_vulkan_args} -DBUILD_TESTS=OFF -DUPDATE_DEPS=OFF -DBUILD_WERROR=OFF
               -DCMAKE_INSTALL_NAME_DIR=@rpath
               -DSYSCONFDIR=/etc  # no build-machine path among the loader's search folders
    BUILD_BYPRODUCTS "${_hefesto_vulkan_prefix}/lib/libvulkan.1.dylib"
    UPDATE_COMMAND "")
endif()
