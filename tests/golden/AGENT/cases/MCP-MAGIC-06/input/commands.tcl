# MCP-MAGIC-06: DRC listing of three metal1 spacing errors (drc_check's script)
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create sp3} result; puts $result
catch {load sp3} result; puts $result
catch {box values 0um 0um 1um 1um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 1.1um 0um 2.1um 1um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 2um 1um 3um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 1.1um 2um 2.1um 3um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0um 4um 1um 5um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 1.1um 4um 2.1um 5um} result; puts $result
catch {paint metal1} result; puts $result
catch {drc *halo} result; puts $result
catch {select top cell} result; puts $result
catch {box grow c 630i} result; puts $result
catch {drc check} result; puts $result
catch {drc catchup} result; puts $result
catch {drc count total} result; puts $result
catch {drc listall why} result; puts $result
catch {drc why} result; puts $result
quit -noprompt
