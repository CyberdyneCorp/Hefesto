# SIMADV-MC-08: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ext
sim dut none input/tb.cir
sim meas add i op op i(v1)
set f [open out/values.csv w]
puts $f name,value
sim mc set -mode process -runs 3 -seed 5
set rs [sim mc run -wait]
set pts [sim runset points $rs]
foreach k {1 2 3} { puts $f "i_n3_s$k,[dict get [sim meas eval [lindex [lindex $pts $k] 1]] i]" }
sim mc set -mode process -runs 6 -seed 5
set rs [sim mc run -wait]
set pts [sim runset points $rs]
foreach k {1 2 3} { puts $f "i_n6_s$k,[dict get [sim meas eval [lindex [lindex $pts $k] 1]] i]" }
close $f
set e [open out/exit.csv w]
puts $e n3_s1,0
puts $e n6_s1,0
puts $e n3_s2,0
puts $e n6_s2,0
puts $e n3_s3,0
puts $e n6_s3,0
close $e
