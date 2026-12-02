# TAPEOUT-FILL-06: gf180mcuD metfill on a 100 um top with a metal1 and a metal2 block: the obstructions in the painted fill.
# Reference script (Magic, Tcl): one result line per command.
catch {drc off} result; puts $result
catch {crashbackups stop} result; puts $result
catch {locking disable} result; puts $result
catch {tech load input/gf180mcuD.tech -noprompt} result; puts $result
catch {snap internal} result; puts $result
catch {load fill06} result; puts $result
catch {box values 30um 30um 50um 50um} result; puts $result
catch {paint metal1} result; puts $result
catch {box values 50um 50um 70um 70um} result; puts $result
catch {paint metal2} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint comment} result; puts $result
catch {cif ostyle metfill} result; puts $result
catch {cif paint difffill filldiff fill06_fill} result; puts $result
catch {cif paint polyfill fillpoly fill06_fill} result; puts $result
catch {cif paint met1fill fillm1 fill06_fill} result; puts $result
catch {cif paint met2fill fillm2 fill06_fill} result; puts $result
catch {cif paint met3fill fillm3 fill06_fill} result; puts $result
catch {cif paint met4fill fillm4 fill06_fill} result; puts $result
catch {cif paint met5fill fillm5 fill06_fill} result; puts $result
catch {load fill06_fill} result; puts $result
catch {save fill06_fill} result; puts $result
quit -noprompt
