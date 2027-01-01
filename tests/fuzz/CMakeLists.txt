# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Coverage-guided fuzz targets (libFuzzer), one per reader of external input
# (capability hefesto-testing-strategy, requirement "Parser fuzzing").
#
# Two modes:
#   HEFESTO_BUILD_FUZZ=ON   libFuzzer executables (preset linux-fuzz: Clang,
#                           HEFESTO_SANITIZERS=address,undefined,fuzzer-no-link).
#                           CI runs every fuzz_* target for a bounded time.
#   otherwise (tests on)    the same targets linked with standalone_main.cpp,
#                           which replays the seed corpus once; each is the
#                           CTest fuzz-seeds.<target> (label "fuzz-seeds"), so
#                           every target compiles and its seeds run on every leg.
#
# Seed corpora live in corpus/<target>/; every target must have one.

set(HEFESTO_FUZZ_TARGETS
  fuzz_tech_file        # technology files (tech-file-format)
  fuzz_mag_reader       # .mag cell files (cell-file-format)
  fuzz_dstyle           # display styles (display-style-files)
  fuzz_cmap             # color maps (display-style-files)
  fuzz_glyphs           # cursor glyphs (display-style-files)
  fuzz_font             # outline fonts (font-labels)
  fuzz_project_file     # hefesto.project (hefesto-settings)
  fuzz_pdk_manifest     # PDK catalog and manifests (hefesto-pdk-manager)
  fuzz_tar_reader       # PDK tar unpacking (hefesto-pdk-manager)
  fuzz_pdk_pack         # offline pack manifests, install progress text (hefesto-pdk-manager)
  fuzz_backup_file      # crash backup and archive files (cell-io-safety)
  fuzz_recent_projects  # recent-projects list (hefesto-pdk-manager)
  fuzz_macro_file       # key-binding files (ui-command-dispatch, m2 design D7)
  fuzz_wiring_section   # the technology `wiring` section (wiring-tool)
  fuzz_wire_segment_file  # `wire segment` coordinate files (wiring-tool)
  fuzz_drc_section      # the technology `drc` section under every style (drc-rule-language)
  fuzz_tcl_sandbox      # the script sandbox (hefesto-scripting, hefesto-security; m4 design D19)
  fuzz_readspice        # readspice's netlist reader (readspice)
  fuzz_toolbar_presets  # layer toolbar presets and DRC report files read as data (ui-gui-managers)
  fuzz_gds_reader       # GDS streams, plain and gzip, read then written (gds-read, gds-write; m5 design D21)
  fuzz_cif_reader       # CIF files read then written (cif-format-io)
  fuzz_cifoutput_section  # the technology `cifoutput` section (mask-output-styles, mask-output-operators)
  fuzz_cifinput_section   # the technology `cifinput` section (mask-input-styles)
  fuzz_lef_reader       # LEF files, plain and gzip (lef-read; m6 design D21)
  fuzz_def_reader       # DEF files after a fixed LEF library, plain and gzip (def-read)
  fuzz_lef_section      # the technology `lef` section (lef-tech-section)
  fuzz_oasis_reader     # OASIS files, plain and gzip, read then written as OASIS and GDS (oasis-format, oasis-read, oasis-write)
  fuzz_ext_reader       # `.ext` netlists read and flattened (EXTSUB, m6 Open Question 1 (a))
  fuzz_sch_reader       # .sch/.sym files read then written (schematic-file-format; m8 design D19)
  fuzz_schem_props      # property strings and brace strings (schematic-file-format; m8 design D19)
  fuzz_schem_bus        # bus and vector notation, net naming (schematic-netlisting; m8 design D19)
  fuzz_schem_expr       # expr evaluation and format substitution (schematic-netlisting; m8 design D19)
  fuzz_lvs_spice        # LVS SPICE/CDL netlists and includes (lvs-netlist-input; m9 design D20)
  fuzz_lvs_setup        # LVS setup files through the sandbox (lvs-setup-file; m9 design D7, D20)
  fuzz_sim_frames       # simulation worker frames and WorkerEngine (simulation-engine-embedding; m9 design D9, D20)
  fuzz_sim_raw          # raw result files, binary and ASCII (simulation-analyses-and-results; m9 design D12, D20)
  fuzz_sim_deck         # raw decks and their includes (simulation-netlist-preparation; m9 design D11, D20)
  fuzz_sim_runset       # run-set point decks from base decks (simulation-sweeps "Point decks"; m9 design D14, D20)
  fuzz_plot_section     # the technology `plot` section (plot-output; m10-plot-route design D20)
  fuzz_pnm_cmap_dstyle  # PNM colour-map and display-style files (plot-output; m10-plot-route design D20)
  fuzz_mzrouter_section # the technology `mzrouter` section (router-maze; m10-plot-route design D20)
  fuzz_extract_section  # the technology `extract` section under every style (extract-tech-section; m7 design D22)
  fuzz_ext_netlist      # `.ext` files flattened and written as SPICE and .sim (netlist-spice-*, netlist-sim; m7 design D22)
  fuzz_res_ext_reader   # extresist's `.ext` input model and the `.res.ext` overlay read (extresist-command; m7 design D22)
  fuzz_extract_layout   # decoded layouts extracted, netlisted and run through extresist (extract-*; m7 design D22)
  fuzz_maze_route       # crafted styles and layouts routed by the maze engine (router-maze; m10-plot-route design D20)
  fuzz_overlay_res_ext  # the 3D overlay `.res.ext` and `.ext` reads and scenes (hefesto-3d-visualization; m10 task 15.3)
  fuzz_iroute_commands  # crafted iroute, *iroute and *mzroute command lines (router-maze-iroute; m10-plot-route design D20)
  fuzz_lvs_verilog      # LVS structural Verilog, .sim and legacy .ext netlists (lvs-netlist-input; m9 tasks.md 6.3)
  fuzz_fill_recipe      # fill recipe data files and their lookup (tapeout-fill-and-density; m13-tapeout-fill design D17)
  fuzz_density_rules    # density rule-set data files and window caps (tapeout-fill-and-density; m13-tapeout-fill design D17)
  fuzz_fill_commands    # crafted fillgen and density command lines (tapeout-fill-and-density; m13-tapeout-fill design D17)
  fuzz_native_fill      # crafted native recipes and small layouts through the lattice fill (tapeout-fill-and-density; m13-tapeout-fill design D17)
  fuzz_shuttle_profile  # shuttle program profiles read and validated (tapeout-shuttle-packages; m13-tapeout-shuttle design D14)
  fuzz_shuttle_info_yaml  # Tiny Tapeout info.yaml YAML subset, read, validated and round-trip written (tapeout-shuttle-packages; m13-tapeout-shuttle D14)
  fuzz_shuttle_ihp_info_json  # IHP doc/info.json read, merged, set and validated (tapeout-shuttle-packages; m13-tapeout-shuttle D14)
  fuzz_shuttle_manifest  # MANIFEST.sha256 read back, rewritten and archived (tapeout-shuttle-packages; m13-tapeout-shuttle D14)
  fuzz_shuttle_paths    # package path templates with placeholders and layout formats (tapeout-shuttle-packages; m13-tapeout-shuttle D14)
  fuzz_block_manifest   # block.json read, written and re-read byte-identical (digital-flow-block-import; m10-digital-flow D17)
  fuzz_macros_entry     # LibreLane MACROS entries, JSON and the minimal YAML reader, preprocessor prefixes (m10-digital-flow D17)
  fuzz_block_import     # crafted LEF + GDS pairs through plan_import in memory (digital-flow-block-import; m10-digital-flow D17)
  fuzz_sim_meas         # measurement expressions, .meas import and measurement kinds (simulation-measurements-and-statistics; m9 design D15, D20)
  fuzz_flow_config      # span-keeping JSON and YAML configurations, random edits, untouched bytes kept (digital-flow-run; m10-digital-flow D17)
  fuzz_magic_drc_rpt    # LibreLane drc.magic.rpt and its mapping to internal units (digital-flow-results; m10-digital-flow D17)
  fuzz_openroad_drc     # OpenROAD routing .drc and KLayout .lyrdb report readers (digital-flow-results; m10-digital-flow D17)
  fuzz_antenna_rpt      # OpenROAD antenna.rpt and a run's lvs.netgen.json (digital-flow-results; m10-digital-flow D17)
)

# M10 reliability (openspec/changes/m10-reliability tasks.md 15.1, design
# D16): each target joins the list once its source exists, so RULES
# (fuzz_em_rules, round 1), DEVCUR, IR and VIS add a source and its
# corpus/<target>/ without editing this file.
foreach(_rel_fuzz IN ITEMS fuzz_em_rules fuzz_device_currents fuzz_current_table fuzz_rel_setup
                           fuzz_rel_run_files fuzz_review_notes)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_rel_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_rel_fuzz})
  endif()
endforeach()

# M13 sign-off checklist (tapeout-signoff-checklist; m13-tapeout-signoff
# design.md D13): each target joins the list once its source exists, so
# MODEL (fuzz_signoff_profile), REPORT (fuzz_signoff_results) and STRUCT
# (fuzz_signoff_gds_scan, fuzz_signoff_oasis_scan) add a source and its
# corpus/<target>/ without editing this file.
foreach(_signoff_fuzz IN ITEMS fuzz_signoff_profile fuzz_signoff_results fuzz_signoff_gds_scan
                               fuzz_signoff_oasis_scan)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_signoff_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_signoff_fuzz})
  endif()
endforeach()
# Round 2 of the sign-off checklist: LAYERS, KLAYOUT, WAIVE, PROVIDERS, CMD.
foreach(_signoff_fuzz IN ITEMS fuzz_signoff_xml fuzz_signoff_lyp fuzz_signoff_lyrdb fuzz_signoff_waivers
                               fuzz_signoff_provider_files fuzz_signoff_command fuzz_signoff_pins)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_signoff_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_signoff_fuzz})
  endif()
endforeach()

# The MCP server's input (m11-agent-mcp-server design D17). fuzz_mcp_arguments
# and fuzz_mcp_uri are written by the TOOLS and RES workstreams and join once
# their sources exist.
list(APPEND HEFESTO_FUZZ_TARGETS fuzz_mcp_framing fuzz_mcp_json fuzz_mcp_messages)
foreach(_mcp_fuzz IN ITEMS fuzz_mcp_arguments fuzz_mcp_uri)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_mcp_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_mcp_fuzz})
  endif()
endforeach()
list(APPEND HEFESTO_FUZZ_TARGETS fuzz_run_dir)  # run-directory and .hefesto files (digital-flow-run; m10-digital-flow D17)
list(APPEND HEFESTO_FUZZ_TARGETS fuzz_digital_commands)  # crafted block/flow command lines, recording process host (m10-digital-flow D17)

# M13 operations (openspec/changes/m13-operations design D20): each target
# joins once its source exists, so the workstreams of rounds 1-3 add a
# source and its corpus/<target>/ without editing this file.
foreach(_ops_fuzz IN ITEMS fuzz_ops_manifest fuzz_ops_signature_line fuzz_ops_template fuzz_ops_crash_raw
                           fuzz_ops_telemetry_queue fuzz_ops_sysreq_table fuzz_ops_crash_json fuzz_ops_tutorial)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_ops_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_ops_fuzz})
  endif()
endforeach()

# The plugin area's readers (m13-plugins design D14): each target joins once
# its source exists, seeds in corpus/fuzz_plugin_<name>/, so the round-1
# workstreams (MANIFEST manifest/semver, CMD command_args/abi_desc, IO
# rect_csv, PERM state_store, LOADER elf_deps/macho_deps) only add files.
foreach(_plugin_fuzz IN ITEMS manifest semver command_args abi_desc rect_csv state_store elf_deps macho_deps panel_tree overlay_dataset script_api)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/fuzz_plugin_${_plugin_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS fuzz_plugin_${_plugin_fuzz})
  endif()
endforeach()

# M13 seal ring (tapeout-seal-ring; m13-tapeout-sealring design D15, task
# 13.1): the `sealring` command, the sky130 templates and the IHP scripts.
foreach(_sealring_fuzz IN ITEMS fuzz_sealring_command fuzz_sealring_sky130_templates fuzz_sealring_ihp_scripts)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_sealring_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_sealring_fuzz})
  endif()
endforeach()

# M10 collaboration and diff (openspec/changes/m10-diff-collab task 13.1):
# the snapshot reader and diff (R1), the conflict sidecar (R2) and the git
# driver arguments and `log` output (R3); each joins once its source exists.
foreach(_collab_fuzz IN ITEMS fuzz_collab_snapshot fuzz_collab_sidecar fuzz_collab_git_args)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_collab_fuzz}.cpp")
    list(APPEND HEFESTO_FUZZ_TARGETS ${_collab_fuzz})
  endif()
endforeach()

if(HEFESTO_BUILD_FUZZ)
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer")
  set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=fuzzer")
  check_cxx_source_compiles([=[
    #include <cstddef>
    #include <cstdint>
    extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t) { return 0; }
  ]=] HEFESTO_HAVE_LIBFUZZER)
  unset(CMAKE_REQUIRED_FLAGS)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(NOT HEFESTO_HAVE_LIBFUZZER)
    message(WARNING "Hefesto: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} has no libFuzzer; "
                    "fuzz targets are skipped (use Clang on Linux, preset linux-fuzz)")
    return()
  endif()
endif()

# hefesto_add_fuzz_target(<name>)
#   Builds <name>.cpp as a libFuzzer executable (HEFESTO_BUILD_FUZZ) or as a
#   seed-replay executable plus its CTest.
function(hefesto_add_fuzz_target name)
  if(NOT IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/corpus/${name}")
    message(FATAL_ERROR "fuzz target ${name} has no seed corpus in tests/fuzz/corpus/${name}/")
  endif()
  if(HEFESTO_BUILD_FUZZ)
    add_executable(${name} ${name}.cpp)
    target_compile_options(${name} PRIVATE -fsanitize=fuzzer)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  else()
    add_executable(${name} ${name}.cpp standalone_main.cpp)
    add_test(NAME fuzz-seeds.${name}
             COMMAND ${name} "${CMAKE_CURRENT_SOURCE_DIR}/corpus/${name}")
    set_tests_properties(fuzz-seeds.${name} PROPERTIES LABELS "unit;fuzz-seeds" TIMEOUT 120)
  endif()
  target_link_libraries(${name} PRIVATE hefesto::core)
  target_compile_definitions(${name} PRIVATE HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  hefesto_set_warnings(${name})
endfunction()

foreach(target IN LISTS HEFESTO_FUZZ_TARGETS)
  hefesto_add_fuzz_target(${target})
endforeach()

# fuzz_drc_section compiles real rule decks when they are available: the
# pinned PDK sets (tests/unit/common/reference_data.hpp) and Magic's
# scmos.tech generated by tests/unit/tech from build/ref/magic.
if(TARGET fuzz_drc_section)
  target_include_directories(fuzz_drc_section PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/common")
  target_compile_definitions(fuzz_drc_section PRIVATE
    HEFESTO_SCMOS_TECH="${CMAKE_BINARY_DIR}/tests/unit/tech/magic-tech/scmos.tech")
endif()

# fuzz_pnm_cmap_dstyle reads the private PNM file parsers
# (src/core/src/plot/tech/reader.hpp, namespace hefesto::plot::detail).
if(TARGET fuzz_pnm_cmap_dstyle)
  target_include_directories(fuzz_pnm_cmap_dstyle PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src")
endif()

# The cifoutput, cifinput and lef section targets also read the pinned PDK
# technologies (tests/unit/common/reference_data.hpp) as bases.
foreach(target IN ITEMS fuzz_cifoutput_section fuzz_cifinput_section fuzz_lef_section)
  if(TARGET ${target})
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/common")
  endif()
endforeach()

# fuzz_extract_section reads the pinned PDK technologies as bases, as the
# mask and lef section targets do (m7 design D22).
if(TARGET fuzz_extract_section)
  target_include_directories(fuzz_extract_section PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/common")
endif()

# The MCP-PROTO transcripts (tests/golden/AGENT/mcp/proto, GOLDEN workstream)
# are replayed as extra seeds of the MCP message targets when they exist.
if(NOT HEFESTO_BUILD_FUZZ AND IS_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/AGENT/mcp/proto")
  foreach(target IN ITEMS fuzz_mcp_framing fuzz_mcp_json fuzz_mcp_messages)
    add_test(NAME fuzz-seeds.${target}.mcp-proto
             COMMAND ${target} "${PROJECT_SOURCE_DIR}/tests/golden/AGENT/mcp/proto")
    set_tests_properties(fuzz-seeds.${target}.mcp-proto PROPERTIES LABELS "unit;fuzz-seeds" TIMEOUT 120)
  endforeach()
endif()

# Regression of fuzz-nightly run 51047844726 (M9 round 11): fuzz_tcl_sandbox
# runs each script with the sandbox root as the working directory and must
# restore the starting one, or libFuzzer cannot write a relative corpus path
# (fuzz-nightly.yml passes `fuzz-corpora/<target>`). Replayed here with a
# relative corpus path: without the restore the second seed cannot be read.
if(NOT HEFESTO_BUILD_FUZZ AND TARGET fuzz_tcl_sandbox)
  add_test(NAME fuzz-seeds.fuzz_tcl_sandbox.relative-corpus
           COMMAND fuzz_tcl_sandbox "corpus/fuzz_tcl_sandbox"
           WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(fuzz-seeds.fuzz_tcl_sandbox.relative-corpus PROPERTIES LABELS "unit;fuzz-seeds" TIMEOUT 120)
endif()
