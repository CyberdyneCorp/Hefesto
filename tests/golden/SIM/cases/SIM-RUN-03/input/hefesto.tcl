# SIM-RUN-03: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new run03
sim dut none input/optran.cir
set f [open out/progress.txt w]
for {set k 0} {$k < 4} {incr k} {set j [sim run]; while {[lindex [sim status $j] 0] ni {completed failed cancelled}} {puts $f "$k [sim status $j]"}}
close $f
sim export $j out/optran.raw -format raw
