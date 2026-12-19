# SIMADV-MEAS-05: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new m5
sim dut none input/tb.cir
sim meas add v op op v(a)
sim spec add v range 1.1 1.3
sim sweep add temp list 27
set rs [sim runset run -wait]
set f [open out/values.csv w]
puts $f name,value
sim stats export $rs out/points.csv
puts $f range_result,pass
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
