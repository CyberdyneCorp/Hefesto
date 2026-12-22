# SIMADV-SW-02: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new levels
sim dut none input/tb.cir
set f [open out/values.csv w]
puts $f name,value
sim sweep add temp lin 0.9 1.1 -step 0.05
set rs [sim runset run -wait]
set pts [sim runset points $rs]
puts $f "lin_n,[llength $pts]"
set k 0; foreach p [sim runset points $rs] { puts $f "lin_$k,[lindex $p 3]"; incr k }
sim sweep remove
sim sweep add param:a dec 1k 1meg 2
set rs [sim runset run -wait]
set pts [sim runset points $rs]
puts $f "dec_n,[llength $pts]"
set k 0; foreach p [sim runset points $rs] { puts $f "dec_$k,[lindex $p 3]"; incr k }
sim sweep remove
sim sweep add param:a oct 1 8 1
set rs [sim runset run -wait]
set pts [sim runset points $rs]
puts $f "oct_n,[llength $pts]"
set k 0; foreach p [sim runset points $rs] { puts $f "oct_$k,[lindex $p 3]"; incr k }
sim sweep remove
sim sweep add param:a dec 1meg 1k 1
set rs [sim runset run -wait]
set pts [sim runset points $rs]
puts $f "decdown_n,[llength $pts]"
set k 0; foreach p [sim runset points $rs] { puts $f "decdown_$k,[lindex $p 3]"; incr k }
sim sweep remove
sim sweep add param:a list 3 1 3
set rs [sim runset run -wait]
set pts [sim runset points $rs]
puts $f "list_n,[llength $pts]"
set k 0; foreach p [sim runset points $rs] { puts $f "list_$k,[lindex $p 3]"; incr k }
sim sweep remove
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
