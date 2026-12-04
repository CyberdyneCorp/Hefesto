# MCP-MAGIC-04: getcell of the sky130 inverter in six orientations, identified
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create top} result; puts $result
catch {load top} result; puts $result
catch {box values 0um 0um 0um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 0} result; puts $result
catch {identify x0} result; puts $result
catch {box values 6um 0um 6um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 90} result; puts $result
catch {identify x1} result; puts $result
catch {box values 12um 0um 12um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 180} result; puts $result
catch {identify x2} result; puts $result
catch {box values 18um 0um 18um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 270} result; puts $result
catch {identify x3} result; puts $result
catch {box values 24um 0um 24um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 h} result; puts $result
catch {identify x4} result; puts $result
catch {box values 30um 0um 30um 0um} result; puts $result
catch {getcell sky130_fd_sc_hd__inv_1 v} result; puts $result
catch {identify x5} result; puts $result
catch {save top} result; puts $result
quit -noprompt
