# SIMADV-SW-05: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new doe
sim dut none input/tb.cir
set f [open out/values.csv w]
puts $f name,value
sim doe oat param:wn:1:3 temp:-40:120
set rs [sim runset run -wait]
set k 0; foreach p [sim runset points $rs] { puts $f "oat_$k,[lindex $p 3]"; incr k }
sim doe off
sim doe lhs -points 10 -seed 7 param:a:0:1 param:b:0:1
set rs [sim runset run -wait]
set k 0; foreach p [sim runset points $rs] { puts $f "lhs_$k,[lindex $p 3]"; incr k }
sim doe off
sim doe random -points 5 -seed 1 param:a:0:1 param:b:0:1
set rs [sim runset run -wait]
set k 0; foreach p [sim runset points $rs] { puts $f "random_$k,[lindex $p 3]"; incr k }
sim doe off
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
