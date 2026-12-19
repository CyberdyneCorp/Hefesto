# SIMADV-MC-06: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new gf
sim dut none input/tb.cir
sim pdk gf180mcuD
sim meas add vout op op v(out)
sim mc set -mode both -runs 1 -seed 1
set rs [sim mc run -wait]
set f [open out/values.csv w]
puts $f name,value
puts $f "vout_s1,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 1] 1]] vout]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
