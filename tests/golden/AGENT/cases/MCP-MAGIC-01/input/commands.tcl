# MCP-MAGIC-01: paint and erase in um through box values (metal1, li1, poly)
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create t} result; puts $result
catch {load t} result; puts $result
catch {box values 0um 0um 2um 0.5um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 1um 0.14um 3um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 0um 1um 1um} result; puts $result
catch {paint li1} result; puts $result
catch {box values 3um 0um 3.15um 2um} result; puts $result
catch {paint poly} result; puts $result
catch {box values 0.5um 0um 1um 1um} result; puts $result
catch {erase metal1,li1} result; puts $result
catch {save t} result; puts $result
quit -noprompt
