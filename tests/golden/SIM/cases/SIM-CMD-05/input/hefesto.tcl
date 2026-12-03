# SIM-CMD-05: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new cmd05
sim dut none input/div.cir
sim bind A in
sim bind A clk
undo
puts [sim bind A]
