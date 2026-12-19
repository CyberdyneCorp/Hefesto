# SIMADV-CO-05: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new inv130
sim dut none input/tb.cir
sim meas add tpd tran delay v(in) 0.9 1 rise v(out) 0.9 1 fall
sim pdk sky130A
sim spec add tpd max 120p
sim spec override tpd ss_* max 180p
sim source Vdd vdd 0 dc 1.8 -supply
sim corners set proc tt ss ff sf fs -temp 27 -supply 1
sim corners select proc
set rs [sim corners run -wait]
set f [open out/values.csv w]
puts $f name,value
set i 0
foreach p [sim runset points $rs] {
  set ev [sim meas eval [lindex $p 1]]
  puts $f "tpd_p$i,[dict get $ev tpd]"
  incr i
}
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
sim stats export $rs out/matrix.csv -format matrix
