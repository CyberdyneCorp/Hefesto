# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_add_plugin(): builds a native Hefesto plugin (capability plugin-sdk, requirement "SDK contents and
# license"; m13-plugins design D6). Shipped in the SDK next to HefestoPluginSDKConfig.cmake and included by it;
# the Hefesto build includes the same file through the build-tree package.
#
#   hefesto_add_plugin(<target>
#                      MANIFEST <plugin.json>
#                      SOURCES <file>...
#                      [OUTPUT_NAME <name>]        library base name (default <target>): lib<name>.so/.dylib
#                      [STAGING_DIR <dir>])        default ${HEFESTO_PLUGIN_STAGING_DIR} or <build>/plugins
#
# The result:
#   - a MODULE library with hidden visibility that exports exactly `hf_plugin_entry` (an exported-symbols list
#     on macOS, a version script on Linux);
#   - the installed form <staging>/<id>/<version>/plugin.json and bin/<platform>/lib<name>.<ext>, the layout
#     that `hefesto-cli --developer-mode --plugin-path <staging>` discovers; the manifest's `entry` for this
#     platform must name that file (checked at configure time);
#   - the CTest `<target>_check_exports`, which lists the library's exported symbols with `nm` and fails unless
#     the only one is `hf_plugin_entry` (conformance item 1).
#
# Platforms: linux-x86_64, linux-aarch64 and macos-arm64 (the manifest's platform names).

include_guard(GLOBAL)

set(_HEFESTO_PLUGIN_SDK_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# hefesto_plugin_platform(<out-var>): this build's platform name in manifest form.
function(hefesto_plugin_platform out)
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _cpu)
  if(_cpu MATCHES "^(arm64|aarch64)$")
    set(_cpu_apple arm64)
    set(_cpu_linux aarch64)
  else()
    set(_cpu_apple "${_cpu}")
    set(_cpu_linux "${_cpu}")
  endif()
  if(APPLE)
    set(${out} "macos-${_cpu_apple}" PARENT_SCOPE)
  else()
    set(${out} "linux-${_cpu_linux}" PARENT_SCOPE)
  endif()
endfunction()

# Reads <key> of the manifest JSON text <json> into <out>, failing with the manifest path on error.
function(_hefesto_plugin_manifest_get out json manifest)
  string(JSON _value ERROR_VARIABLE _error GET "${json}" ${ARGN})
  if(_error)
    message(FATAL_ERROR "hefesto_add_plugin: ${manifest}: cannot read '${ARGN}': ${_error}")
  endif()
  set(${out} "${_value}" PARENT_SCOPE)
endfunction()

# The export control of <target>: only hf_plugin_entry is exported.
function(_hefesto_plugin_exports target)
  set(_dir "${CMAKE_CURRENT_BINARY_DIR}/${target}.exports")
  if(APPLE)
    file(WRITE "${_dir}/exported_symbols.txt" "_hf_plugin_entry\n")
    target_link_options(${target} PRIVATE "LINKER:-exported_symbols_list,${_dir}/exported_symbols.txt")
  else()
    file(WRITE "${_dir}/version.map" "{\n  global: hf_plugin_entry;\n  local: *;\n};\n")
    target_link_options(${target} PRIVATE "LINKER:--version-script=${_dir}/version.map")
  endif()
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
               "${_dir}/$<IF:$<PLATFORM_ID:Darwin>,exported_symbols.txt,version.map>")
endfunction()

function(hefesto_add_plugin target)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "MANIFEST;OUTPUT_NAME;STAGING_DIR" "SOURCES")
  if(NOT ARG_MANIFEST OR NOT ARG_SOURCES)
    message(FATAL_ERROR "hefesto_add_plugin(${target}): MANIFEST and SOURCES are required")
  endif()
  if(ARG_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "hefesto_add_plugin(${target}): unknown arguments ${ARG_UNPARSED_ARGUMENTS}")
  endif()
  get_filename_component(_manifest "${ARG_MANIFEST}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_manifest}")
  file(READ "${_manifest}" _json)
  _hefesto_plugin_manifest_get(_id "${_json}" "${_manifest}" id)
  _hefesto_plugin_manifest_get(_version "${_json}" "${_manifest}" version)

  set(_name "${target}")
  if(ARG_OUTPUT_NAME)
    set(_name "${ARG_OUTPUT_NAME}")
  endif()
  set(_staging "${ARG_STAGING_DIR}")
  if(NOT _staging)
    set(_staging "${HEFESTO_PLUGIN_STAGING_DIR}")
  endif()
  if(NOT _staging)
    set(_staging "${CMAKE_BINARY_DIR}/plugins")
  endif()
  hefesto_plugin_platform(_platform)
  if(APPLE)
    set(_suffix ".dylib")
  else()
    set(_suffix ".so")
  endif()
  set(_root "${_staging}/${_id}/${_version}")
  set(_bin "${_root}/bin/${_platform}")
  string(JSON _entry ERROR_VARIABLE _entry_error GET "${_json}" entry "${_platform}")
  if(_entry_error)
    message(WARNING "hefesto_add_plugin(${target}): ${_manifest} has no entry for ${_platform}; "
                    "the staged plugin will not load here")
  elseif(NOT _entry STREQUAL "bin/${_platform}/lib${_name}${_suffix}")
    message(FATAL_ERROR "hefesto_add_plugin(${target}): ${_manifest} entry.${_platform} is '${_entry}', "
                        "but the library is bin/${_platform}/lib${_name}${_suffix}")
  endif()

  add_library(${target} MODULE ${ARG_SOURCES})
  target_link_libraries(${target} PRIVATE Hefesto::PluginSDK)
  set_target_properties(${target} PROPERTIES
    OUTPUT_NAME "${_name}"
    PREFIX "lib"
    SUFFIX "${_suffix}"
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    LIBRARY_OUTPUT_DIRECTORY "${_bin}"
    HEFESTO_PLUGIN_ID "${_id}"
    HEFESTO_PLUGIN_VERSION "${_version}"
    HEFESTO_PLUGIN_ROOT "${_root}")
  foreach(_config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${_config}" _config)
    set_target_properties(${target} PROPERTIES LIBRARY_OUTPUT_DIRECTORY_${_config} "${_bin}")
  endforeach()
  _hefesto_plugin_exports(${target})
  configure_file("${_manifest}" "${_root}/plugin.json" COPYONLY)

  if(COMMAND add_test)
    add_test(NAME ${target}_check_exports
             COMMAND "${CMAKE_COMMAND}" -DLIBRARY=$<TARGET_FILE:${target}> -DNM=${CMAKE_NM} -DAPPLE=${APPLE}
                     -P "${_HEFESTO_PLUGIN_SDK_CMAKE_DIR}/HefestoCheckExports.cmake")
    set_tests_properties(${target}_check_exports PROPERTIES LABELS "plugin-sdk")
  endif()
endfunction()
