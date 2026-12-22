# SIMADV-CO-06: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new co6
sim pdk sky130A
sim source Vdd vdd 0 dc 1.8 -supply
set f [open out/values.csv w]
puts $f name,value
catch {sim corners set dup -tuples tt:27:1.0 tt:27:1} r; puts $f "dup_tt,$r"
catch {sim corners set dup2 -tuples ss:125:0.9 ff:-40:1.1 ss:125:0.90} r; puts $f "dup_ss,$r"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
