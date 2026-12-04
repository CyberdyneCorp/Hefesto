# TAPEOUT-FILL-05: gf180mcuD metfill on an empty 100 um top (comment layer only): cif paint of every fill layer into fill05_fill.
# Reference script (Magic, Tcl): one result line per command.
catch {drc off} result; puts $result
catch {crashbackups stop} result; puts $result
catch {locking disable} result; puts $result
catch {tech load input/gf180mcuD.tech -noprompt} result; puts $result
catch {snap internal} result; puts $result
catch {load fill05} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint comment} result; puts $result
catch {cif ostyle metfill} result; puts $result
catch {cif paint difffill filldiff fill05_fill} result; puts $result
catch {cif paint polyfill fillpoly fill05_fill} result; puts $result
catch {cif paint met1fill fillm1 fill05_fill} result; puts $result
catch {cif paint met2fill fillm2 fill05_fill} result; puts $result
catch {cif paint met3fill fillm3 fill05_fill} result; puts $result
catch {cif paint met4fill fillm4 fill05_fill} result; puts $result
catch {cif paint met5fill fillm5 fill05_fill} result; puts $result
catch {load fill05_fill} result; puts $result
catch {save fill05_fill} result; puts $result
quit -noprompt
