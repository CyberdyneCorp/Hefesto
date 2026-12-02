# TAPEOUT-FILL-03: wafflefill variant () on a 100 um tile with met1 obstructions leaving 1.5, 2 and 4 um channels (every other fill layer blocked).
# Reference script (Magic, Tcl): one result line per command.
catch {drc off} result; puts $result
catch {crashbackups stop} result; puts $result
catch {locking disable} result; puts $result
catch {tech load input/sky130A-GDS.tech -noprompt} result; puts $result
catch {tech unlock *} result; puts $result
catch {scalegrid 1 2} result; puts $result
catch {snap internal} result; puts $result
catch {load fill03} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint COMMENT} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint DIFFBLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint POLYBLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint LIBLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint MET2BLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint MET3BLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint MET4BLOCK} result; puts $result
catch {box values 0um 0um 100um 100um} result; puts $result
catch {paint MET5BLOCK} result; puts $result
catch {box values 10um 10um 40um 90um} result; puts $result
catch {paint MET1} result; puts $result
catch {box values 41.5um 10um 60um 90um} result; puts $result
catch {paint MET1} result; puts $result
catch {box values 62um 10um 75um 90um} result; puts $result
catch {paint MET1} result; puts $result
catch {box values 79um 10um 90um 90um} result; puts $result
catch {paint MET1} result; puts $result
catch {cif ostyle wafflefill()} result; puts $result
catch {gds datestamp 0} result; puts $result
catch {gds write fill03} result; puts $result
quit -noprompt
