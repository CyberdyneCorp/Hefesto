# SIM-RES-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res04
sim dut none input/rc1.cir
set j [sim run]
while {[lindex [sim status $j] 1] < 0.4 && [lindex [sim status $j] 0] ni {completed failed cancelled}} {after 1}
sim pause $j
after 100
sim resume $j
while {[lindex [sim status $j] 0] ni {completed failed cancelled}} {after 10}
sim export $j out/rc1.raw -format raw
