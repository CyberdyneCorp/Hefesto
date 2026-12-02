# SIM-RES-07: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res07
sim dut none input/ladder.cir
set job [lindex [sim run -wait] 0]
sim export $job out/ladder.raw -format raw
