# SIMADV-CO-06: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new co6
sim pdk sky130A
sim source Vdd vdd 0 dc 1.8 -supply
sim corners set signoff -tuples ss:125:0.9 ff:-40:1.1 tt:27:1.0
sim corners select signoff
set f [open out/values.csv w]
puts $f name,value
set k 0
foreach line [sim corners list] { }
foreach n {ss_125_1v62 ff_m40_1v98 tt_27_1v8} { puts $f corner_$k,$n; incr k }
catch {sim corners set dup -tuples tt:27:1.0 tt:27:1} r; puts $f "duplicate,$r"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
