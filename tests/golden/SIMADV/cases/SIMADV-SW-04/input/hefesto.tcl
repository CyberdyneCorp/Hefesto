# SIMADV-SW-04: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new pd
sim dut none input/wn2.cir
sim meas add i op op i(v1)
sim sweep add param:wn list 2
set rs [sim runset run -wait]
set e [open out/exit.csv w]
puts $e wn2,0
puts $e vdd2,0
close $e
set m [open out/messages.txt w]; close $m
set f [open out/values.csv w]; puts $f name,value
puts $f "i_wn2,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 0] 1]] i]"
sim testbench new pd2
sim dut none input/vdd2.cir
sim meas add v op op v(a)
set job [lindex [sim run -wait] 0]
puts $f "v_vdd2,[dict get [sim meas eval $job] v]"
close $f
