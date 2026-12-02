# TAPEOUT-FILL-DEN-01: cif list coverage m1_all box on 70 um windows: empty, half, full, a split (non-Manhattan) tile, an empty cell.
# Reference script (Magic, Tcl): one result line per command.
catch {drc off} result; puts $result
catch {crashbackups stop} result; puts $result
catch {locking disable} result; puts $result
catch {tech load input/sky130A.tech -noprompt} result; puts $result
catch {snap internal} result; puts $result
catch {load den01} result; puts $result
catch {box values 100um 0um 135um 70um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 200um 0um 270um 70um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 300um 0um 370um 70um} result; puts $result
catch {splitpaint ne metal1} result; puts $result
catch {cif ostyle density} result; puts $result
catch {box values 0um 0um 70um 70um} result; puts $result
catch {cif list coverage m1_all box} result; puts $result
catch {box values 100um 0um 170um 70um} result; puts $result
catch {cif list coverage m1_all box} result; puts $result
catch {box values 200um 0um 270um 70um} result; puts $result
catch {cif list coverage m1_all box} result; puts $result
catch {box values 300um 0um 370um 70um} result; puts $result
catch {cif list coverage m1_all box} result; puts $result
catch {load den01_empty} result; puts $result
catch {box values 0um 0um 70um 70um} result; puts $result
catch {cif list coverage m1_all box} result; puts $result
quit -noprompt
