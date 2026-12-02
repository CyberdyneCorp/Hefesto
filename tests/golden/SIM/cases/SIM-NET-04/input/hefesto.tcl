# SIM-NET-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net04
sim dut layout inv
sim deck write out/deck.spice
