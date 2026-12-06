# SIMADV-MC-07: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ihp
sim dut none input/tb.cir
sim pdk sg13g2
sim meas add vgs op op v(d)
sim mc set -mode mismatch -runs 1 -seed 1
set rs [sim mc run -wait]
set f [open out/values.csv w]
puts $f name,value
puts $f "vgs_s1,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 1] 1]] vgs]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
