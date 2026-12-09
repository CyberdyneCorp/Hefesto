# SIMADV-MC-12: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ustat
sim dut none input/tb.cir
sim meas add vout op op v(out)
sim mc param rload gauss 10k 0.05 3
sim mc set -mode process -runs 1 -seed 1
set rs [sim mc run -wait]
set pts [sim runset points $rs]
set f [open out/values.csv w]
puts $f name,value
puts $f "vout_nom,[dict get [sim meas eval [lindex [lindex $pts 0] 1]] vout]"
puts $f "vout_s1,[dict get [sim meas eval [lindex [lindex $pts 1] 1]] vout]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
