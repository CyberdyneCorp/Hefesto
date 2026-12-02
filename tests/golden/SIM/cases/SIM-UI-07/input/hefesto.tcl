# SIM-UI-07: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui07
sim dut none input/div.cir
set job [lindex [sim run -wait] 0]
sim export $job out/div.raw -format raw
sim view trace add $job op1 v(out)
