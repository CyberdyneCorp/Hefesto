# SIM-UI-01: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui01
sim pdk sky130A
sim dut none input/inv_tt.cir
sim corner sweep tt,ss -temp 27
set jobs [sim run -all -wait]
foreach j $jobs {sim view trace add $j tran1 v(out) -panel 0}
