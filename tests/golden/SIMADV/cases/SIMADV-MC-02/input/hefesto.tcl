# SIMADV-MC-02: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new rng
sim dut none input/tb.cir
sim meas add p op op v(a)
set job [lindex [sim run -wait] 0]
set f [open out/values.csv w]
puts $f name,value
puts $f "p_1,[dict get [sim meas eval $job] p]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
