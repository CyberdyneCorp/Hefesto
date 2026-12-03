# SIM-NET-12: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net12
sim dut layout inv
sim analysis add op
set a [lindex [sim run -wait] 0]
box 0 30 4 34
paint metal1
set b [lindex [sim run -wait] 0]
set c [lindex [sim run -regenerate -wait] 0]
