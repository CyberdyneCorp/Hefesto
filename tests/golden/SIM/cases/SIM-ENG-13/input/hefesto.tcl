# SIM-ENG-13: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new eng13
sim pdk sg13g2
sim dut none input/inv.cir
set job [lindex [sim run -wait] 0]
sim export $job out/inv.raw -format raw
