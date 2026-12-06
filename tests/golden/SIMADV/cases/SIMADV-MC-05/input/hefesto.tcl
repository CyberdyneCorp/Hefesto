# SIMADV-MC-05: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new diff
sim dut none input/tb.cir
sim pdk sky130A
sim meas add outp op op v(outp)
sim meas add outn op op v(outn)
sim meas expr vos outp - outn
set f [open out/values.csv w]
puts $f name,value
sim mc set -mode mismatch -runs 1 -seed 1
set rs [sim mc run -wait]
puts $f "vos_mismatch,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 1] 1]] vos]"
sim mc set -mode process -runs 1 -seed 1
set rs [sim mc run -wait]
puts $f "vos_process,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 1] 1]] vos]"
sim mc set -mode both -runs 1 -seed 1
set rs [sim mc run -wait]
puts $f "vos_both,[dict get [sim meas eval [lindex [lindex [sim runset points $rs] 1] 1]] vos]"
close $f
set e [open out/exit.csv w]; foreach m {mismatch process both} { puts $e $m,0 }; close $e
