# MCP-MAGIC-07: flat extraction of the sky130 inverter to SPICE (extract's script)
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {load sky130_fd_sc_hd__inv_1} result; puts $result
catch {extract all} result; puts $result
catch {ext2spice} result; puts $result
quit -noprompt
