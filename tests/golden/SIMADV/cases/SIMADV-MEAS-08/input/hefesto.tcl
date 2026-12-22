# SIMADV-MEAS-08: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new inv130
sim dut none input/tb.cir
sim meas add tpd tran delay v(in) 0.9 1 rise v(out) 0.9 1 fall
sim pdk sky130A
sim source Vdd vdd 0 dc 1.8 -supply
sim corners set proc tt ss ff sf fs -temp 27 -supply 1
sim corners select proc
sim mc set -mode mismatch -runs 2 -seed 1
set rs [sim runset run -wait]
sim stats export $rs out/statistics.csv -format statistics
set f [open out/values.csv w]
puts $f name,value
set i 0
foreach p [sim runset points $rs] { if {[expr {[lindex $p 0] % 3}] == 0} { puts $f "tpd_p$i,[dict get [sim meas eval [lindex $p 1]] tpd]"; incr i } }
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
