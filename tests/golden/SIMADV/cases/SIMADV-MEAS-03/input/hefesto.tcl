# SIMADV-MEAS-03: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new m3
sim meas expr prec -2^2 + 10/4
sim meas add a0 tran max v(a0)
sim meas expr fc 1meg
sim meas expr gbw a0 * fc
sim meas expr lnzero ln(0)
set f [open out/values.csv w]
puts $f name,value
set job [sim import input/one.raw]
set ev [sim meas eval $job]
set v [dict get $ev prec]; if {[string match novalue* $v]} { set v novalue }; puts $f "prec,$v"
set v [dict get $ev gbw]; if {[string match novalue* $v]} { set v novalue }; puts $f "gbw,$v"
set v [dict get $ev lnzero]; if {[string match novalue* $v]} { set v novalue }; puts $f "lnzero,$v"
sim meas expr a 1
sim meas expr b a
sim meas delete a
catch {sim meas expr a b + 1} r; puts $f "cycle,$r"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
