# SIMADV-MEAS-02: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new m2
sim meas add h1_dcgain ac dcgain v(h1)
sim meas add h1_ugbw ac ugbw v(h1)
sim meas add h1_bw3db ac bw3db v(h1)
sim meas add h1_pm ac phase_margin v(h1)
sim meas add h1_gm ac gain_margin v(h1)
sim meas add h3_dcgain ac dcgain v(h3)
sim meas add h3_ugbw ac ugbw v(h3)
sim meas add h3_bw3db ac bw3db v(h3)
sim meas add h3_pm ac phase_margin v(h3)
sim meas add h3_gm ac gain_margin v(h3)
set f [open out/values.csv w]
puts $f name,value
set job [sim import input/ac.raw]
set ev [sim meas eval $job]
set v [dict get $ev h1_dcgain]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_dcgain,$v"
set v [dict get $ev h1_ugbw]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_ugbw,$v"
set v [dict get $ev h1_bw3db]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_bw3db,$v"
set v [dict get $ev h1_pm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_pm,$v"
set v [dict get $ev h1_gm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_gm,$v"
set v [dict get $ev h3_dcgain]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_dcgain,$v"
set v [dict get $ev h3_ugbw]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_ugbw,$v"
set v [dict get $ev h3_bw3db]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_bw3db,$v"
set v [dict get $ev h3_pm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_pm,$v"
set v [dict get $ev h3_gm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_gm,$v"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
