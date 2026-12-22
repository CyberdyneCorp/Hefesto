# SIMADV-MEAS-09: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new late
sim dut none input/tb.cir
sim sweep add param:r2 lin 1k 2.9k -points 20
set rs [sim runset run -wait]
set before [llength [sim jobs]]
sim meas add vout op op v(out)
set f [open out/values.csv w]
puts $f name,value
set i 0
foreach p [sim runset points $rs] {
  set ev [sim meas eval [lindex $p 1]]
  puts $f "vout_p$i,[dict get $ev vout]"
  incr i
}
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
if {[llength [sim jobs]] != $before} { error {jobs ran} }
