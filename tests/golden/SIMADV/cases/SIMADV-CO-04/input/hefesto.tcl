# SIMADV-CO-04: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new co4
sim dut none input/tb.cir
sim meas add v op op v(out)
set job [lindex [sim run -wait] 0]
set f [open out/values.csv w]
puts $f name,value
puts $f "vout_ss,[dict get [sim meas eval $job] v]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
