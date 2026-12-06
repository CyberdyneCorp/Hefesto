# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The SDK part of src/sdk/CMakeLists.txt (m13-plugins tasks 4.3, 4.4; owner SDK), included after the
# hefesto::plugin_abi target exists:
#   - the build-tree CMake package in ${HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR}, which plugins/samples and the
#     fixtures use exactly as an SDK user uses the installed one (design D6);
#   - the install rules of the SDK archive (capability plugin-sdk, Requirement "SDK contents and license"),
#     component PluginSDK, excluded from a plain `cmake --install`:
#       cmake --install <build> --component PluginSDK --prefix <dir>
#     gives include/hefesto/{plugin.h,plugin.hpp,plugin_build_id.h}, cmake/HefestoPluginSDK*.cmake,
#     lib/pkgconfig/hefesto-plugin.pc, samples/{hello-c,hello-cpp,rect-csv-io}/ and LICENSE.
# The packaging tool, harness, Tcl stubs and docs join the same component in later rounds.

include(CMakePackageConfigHelpers)

set(_sdk_src "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(_sdk_src "${_sdk_src}" ABSOLUTE)

# The SDK version is the API version it targets (major.minor from plugin.h) with patch 0.
file(STRINGS "${_sdk_src}/include/hefesto/plugin.h" _sdk_major REGEX "^#define HF_API_VERSION_MAJOR [0-9]+")
file(STRINGS "${_sdk_src}/include/hefesto/plugin.h" _sdk_minor REGEX "^#define HF_API_VERSION_MINOR [0-9]+")
file(STRINGS "${_sdk_src}/include/hefesto/plugin.h" _sdk_prov REGEX "^#define HF_API_PROVISIONAL [0-9]+")
string(REGEX REPLACE ".* " "" _sdk_major "${_sdk_major}")
string(REGEX REPLACE ".* " "" _sdk_minor "${_sdk_minor}")
string(REGEX REPLACE ".* " "" HEFESTO_PLUGIN_SDK_PROVISIONAL "${_sdk_prov}")
set(HEFESTO_PLUGIN_SDK_VERSION "${_sdk_major}.${_sdk_minor}.0")

# ---- build-tree package ----------------------------------------------------------------------------------
set(HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR "${CMAKE_BINARY_DIR}/sdk/cmake" CACHE INTERNAL
    "The build-tree HefestoPluginSDKConfig.cmake (find_package(HefestoPluginSDK) inside the Hefesto build)")
set(_dir "${HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR}")
get_target_property(_sdk_includes hefesto_plugin_abi INTERFACE_INCLUDE_DIRECTORIES)
string(REGEX REPLACE "\\$<BUILD_INTERFACE:([^>]*)>" "\\1" _sdk_includes "${_sdk_includes}")
set(PACKAGE_INIT_CODE "set(HEFESTO_PLUGIN_SDK_INCLUDE_DIRS \"${_sdk_includes}\")")
set(HEFESTO_PLUGIN_SDK_FLAVOUR "the Hefesto build tree")
configure_file("${_sdk_src}/cmake/HefestoPluginSDKConfig.cmake.in" "${_dir}/HefestoPluginSDKConfig.cmake" @ONLY)
foreach(_file IN ITEMS HefestoPluginSDKFunctions.cmake HefestoCheckExports.cmake)
  configure_file("${_sdk_src}/cmake/${_file}" "${_dir}/${_file}" COPYONLY)
endforeach()
write_basic_package_version_file("${_dir}/HefestoPluginSDKConfigVersion.cmake"
  VERSION "${HEFESTO_PLUGIN_SDK_VERSION}" COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)

# ---- installed package (the SDK archive) -----------------------------------------------------------------
set(_install "${CMAKE_BINARY_DIR}/sdk/install")
set(PACKAGE_INIT_CODE [=[get_filename_component(_hefesto_plugin_sdk_prefix "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(HEFESTO_PLUGIN_SDK_INCLUDE_DIRS "${_hefesto_plugin_sdk_prefix}/include")]=])
set(HEFESTO_PLUGIN_SDK_FLAVOUR "an installed SDK")
configure_file("${_sdk_src}/cmake/HefestoPluginSDKConfig.cmake.in" "${_install}/HefestoPluginSDKConfig.cmake" @ONLY)
write_basic_package_version_file("${_install}/HefestoPluginSDKConfigVersion.cmake"
  VERSION "${HEFESTO_PLUGIN_SDK_VERSION}" COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
configure_file("${_sdk_src}/pkgconfig/hefesto-plugin.pc.in" "${_install}/hefesto-plugin.pc" @ONLY)

set(_component COMPONENT PluginSDK EXCLUDE_FROM_ALL)
install(FILES "${_sdk_src}/include/hefesto/plugin.h" "${_sdk_src}/include/hefesto/plugin.hpp"
              "${HEFESTO_PLUGIN_SDK_GENERATED_INCLUDE}/hefesto/plugin_build_id.h"
        DESTINATION include/hefesto ${_component})
install(FILES "${_install}/HefestoPluginSDKConfig.cmake" "${_install}/HefestoPluginSDKConfigVersion.cmake"
              "${_sdk_src}/cmake/HefestoPluginSDKFunctions.cmake" "${_sdk_src}/cmake/HefestoCheckExports.cmake"
        DESTINATION cmake ${_component})
install(FILES "${_install}/hefesto-plugin.pc" DESTINATION lib/pkgconfig ${_component})
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION . ${_component})
install(DIRECTORY "${PROJECT_SOURCE_DIR}/plugins/samples/hello-c" "${PROJECT_SOURCE_DIR}/plugins/samples/hello-cpp"
                  "${PROJECT_SOURCE_DIR}/plugins/samples/rect-csv-io"
        DESTINATION samples ${_component})
