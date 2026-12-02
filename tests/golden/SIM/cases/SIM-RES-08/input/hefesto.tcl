# SIM-RES-08: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res08
sim dut none input/div.cir
set job [lindex [sim run -wait] 0]
sim export $job out/div.raw -format raw
puts [glob -tails -directory sim/$job *]
