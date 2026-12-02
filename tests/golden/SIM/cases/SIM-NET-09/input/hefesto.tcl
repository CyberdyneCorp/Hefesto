# SIM-NET-09: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net09
sim pdk sky130A
sim dut none input/p_tt_27_1p0.cir
sim corner sweep tt,ss -temp 27,-40 -supply 1.0,0.9
foreach j [sim run -all -wait] {puts $j}
