# SIM-RES-03: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res03
sim dut none input/stiff.cir
set job [lindex [sim run -wait] 0]
sim export $job out/stiff.raw -format raw
