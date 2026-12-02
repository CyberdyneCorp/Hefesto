# SIM-ENG-11: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
# result budget 256 MiB (testbench setting; the sim command has no budget option yet)
sim testbench new eng11
sim pdk sky130A
sim dut none input/inv_tt.cir
sim corner sweep tt,ff,ss,sf,fs -temp 27
sim engine workers 1
set one [sim run -all -wait]
sim engine workers 4
set four [sim run -all -wait]
foreach c {tt ff ss sf fs} j $four {sim export $j out/inv_$c.raw -format raw}
