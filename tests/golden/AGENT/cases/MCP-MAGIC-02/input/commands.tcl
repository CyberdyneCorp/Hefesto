# MCP-MAGIC-02: labels with justification on metal1
# Reference script (Magic, Tcl): one result line per command.
catch {tech load input/sky130A -noprompt} result; puts $result
catch {drc off} result; puts $result
catch {addpath input} result; puts $result
catch {cellname create t} result; puts $result
catch {load t} result; puts $result
catch {box values 0um 0um 2um 1um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 0.2um 0.2um 0.4um 0.4um} result; puts $result
catch {label A n metal1} result; puts $result
catch {box values 1.4um 0.4um 1.6um 0.6um} result; puts $result
catch {label Y s metal1} result; puts $result
catch {box values 1um 0.5um 1um 0.5um} result; puts $result
catch {label B center metal1} result; puts $result
catch {save t} result; puts $result
quit -noprompt
