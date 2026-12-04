# MCP-MAGIC-05: copy by an offset, move to a point, delete a selection
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create t} result; puts $result
catch {load t} result; puts $result
catch {box values 0um 0um 1um 1um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 2um 1um 3um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 0um 1um 1um} result; puts $result
catch {select area metal1} result; puts $result
catch {copy e 2um} result; puts $result
catch {box values 0um 2um 1um 3um} result; puts $result
catch {select area metal1} result; puts $result
catch {move to 4um 4um} result; puts $result
catch {box values 2um 0um 3um 1um} result; puts $result
catch {select area metal1} result; puts $result
catch {delete} result; puts $result
catch {save t} result; puts $result
quit -noprompt
