# SIM-ENG-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim engine workers 1
sim testbench new eng04
sim dut none input/a.cir
set a [sim run]
sim dut none input/b.cir
set b [sim run]
set f [open out/timeline.txt w]
while {[lindex [sim status $a] 0] ni {completed failed cancelled}} {puts $f "B [sim status $b]"}
close $f
sim engine workers 4
