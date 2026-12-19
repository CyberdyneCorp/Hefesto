# SIMADV-SW-06: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new inv130
sim dut none input/tb.cir
sim meas add tpd tran delay v(in) 0.9 1 rise v(out) 0.9 1 fall
sim source Vdd vdd 0 dc 1.8 -supply
sim sweep add temp list -40 0 27 125
sim sweep add supply lin 0.9 1.1 -points 3
set f [open out/values.csv w]
puts $f name,value
sim engine workers 1
set rs [sim runset run -wait]
set i 0
foreach p [sim runset points $rs] {
  set ev [sim meas eval [lindex $p 1]]
  puts $f "w1_tpd_p$i,[dict get $ev tpd]"
  incr i
}
sim engine workers 4
set rs [sim runset run -wait]
set i 0
foreach p [sim runset points $rs] {
  set ev [sim meas eval [lindex $p 1]]
  puts $f "wn_tpd_p$i,[dict get $ev tpd]"
  incr i
}
close $f
set e [open out/exit.csv w]
puts $e p0,0
puts $e p1,0
puts $e p2,0
puts $e p3,0
puts $e p4,0
puts $e p5,0
puts $e p6,0
puts $e p7,0
puts $e p8,0
puts $e p9,0
puts $e p10,0
puts $e p11,0
close $e
