# SIMADV-MEAS-04: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new m4
sim dut none input/meas.cir
set job [lindex [sim run -wait] 0]
set f [open out/values.csv w]
puts $f name,value
puts $f "tpd,[dict get [sim meas eval $job] tpd]"
puts $f "vat,[dict get [sim meas eval $job] vat]"
puts $f "tw,[dict get [sim meas eval $job] tw]"
puts $f "vavg,[dict get [sim meas eval $job] vavg]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
