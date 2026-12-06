# SIMADV-MC-10: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new crash
sim dut none input/tb.cir
sim mc set -mode process -runs 500 -seed 1 -failed exclude
catch {sim mc run -wait} r
set f [open out/values.csv w]
puts $f name,value
set c 0; set x 0; set idx {}
foreach p [sim runset points [lindex [sim runset list] end]] { if {[lindex $p 2] eq "completed"} { incr c } else { incr x; set idx [expr {[lindex $p 0] - 1}] } }
puts $f completed,[expr {$c - 1}]
puts $f failed,$x
puts $f failed_index,$idx
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
