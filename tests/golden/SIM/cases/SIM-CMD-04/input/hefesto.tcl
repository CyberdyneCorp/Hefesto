# SIM-CMD-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new cmd04
sim pdk sky130A
sim dut none input/inv_tt.cir
sim corner sweep tt,ss,xx -temp 27
sim run -all -wait
