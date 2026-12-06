# SIMADV-SW-09: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new big
sim dut none input/tb.cir
sim source Vin in 0 pulse 0 1 1n 1p 1p 5n 10n
sim sweep add param:a lin 1 100 -points 100
sim sweep add param:b lin 1 100 -points 100
sim sweep add param:c lin 1 100 -points 100
set f [open out/values.csv w]
puts $f name,value
catch {sim runset run -wait} r; puts $f "too_many,$r"
catch {sim sweep add source:Vin lin 0 1 -points 2} r; puts $f "pulse,$r"
puts $f "jobs,[llength [sim jobs]]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
