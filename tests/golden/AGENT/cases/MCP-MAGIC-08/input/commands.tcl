# MCP-MAGIC-08: hierarchical extraction of two inverters to SPICE
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create top} result; puts $result
catch {load top} result; puts $result
catch {box values 0um 0um 0um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 0} result; puts $result
catch {identify x0} result; puts $result
catch {box values 5um 0um 5um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 0} result; puts $result
catch {identify x1} result; puts $result
catch {save top} result; puts $result
catch {extract all} result; puts $result
catch {ext2spice hierarchy on} result; puts $result
catch {ext2spice} result; puts $result
quit -noprompt
