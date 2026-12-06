# SIMADV-MC-03: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new rep
sim dut none input/tb.cir
sim meas add i op op i(v1)
set f [open out/values.csv w]
puts $f name,value
foreach k {1 2} { sim engine reset; set job [lindex [sim run -wait] 0]; puts $f "i_run$k,[dict get [sim meas eval $job] i]" }
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
