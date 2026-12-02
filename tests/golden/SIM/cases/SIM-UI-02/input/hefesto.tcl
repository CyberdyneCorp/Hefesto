# SIM-UI-02: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui02
sim dut none input/tran.cir
set job [lindex [sim run -wait] 0]
sim export $job out/tran.raw -format raw
sim view trace add $job tran1 v(out)
sim view fit
