# SIM-RES-05: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res05
sim dut none input/vdd.cir
set job [lindex [sim run -wait] 0]
sim export $job out/vdd.raw -format raw
