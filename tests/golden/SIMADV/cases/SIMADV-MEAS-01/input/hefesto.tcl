# SIMADV-MEAS-01: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new m1
sim meas add pp tran pp v(y) -from 0.5 -to 2.5
sim meas add integ tran integ v(y)
sim meas add deriv1 tran deriv_at v(y) 1
sim meas add minat tran min_at v(y)
sim meas add maxat tran max_at v(y)
sim meas add whenlast tran when v(y) -1 rise last
set f [open out/values.csv w]
puts $f name,value
set job [sim import input/tri.raw]
set ev [sim meas eval $job]
set v [dict get $ev pp]; if {[string match novalue* $v]} { set v novalue }; puts $f "pp,$v"
set v [dict get $ev integ]; if {[string match novalue* $v]} { set v novalue }; puts $f "integ,$v"
set v [dict get $ev deriv1]; if {[string match novalue* $v]} { set v novalue }; puts $f "deriv1,$v"
set v [dict get $ev minat]; if {[string match novalue* $v]} { set v novalue }; puts $f "minat,$v"
set v [dict get $ev maxat]; if {[string match novalue* $v]} { set v novalue }; puts $f "maxat,$v"
set v [dict get $ev whenlast]; if {[string match novalue* $v]} { set v novalue }; puts $f "whenlast,$v"
sim testbench new m1b
sim meas add tf tran falltime v(y) 0 1
set job [sim import input/fall.raw]
set ev [sim meas eval $job]
set v [dict get $ev tf]; if {[string match novalue* $v]} { set v novalue }; puts $f "tf,$v"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
