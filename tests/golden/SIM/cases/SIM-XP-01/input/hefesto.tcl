# SIM-XP-01: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new xp01
sim dut none input/chain.cir
sim pdk sky130A
set job [lindex [sim run -wait] 0]
sim export $job out/chain.raw -format raw
