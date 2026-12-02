# SIM-NET-10: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net10
catch {sim dut none input/shell.cir; sim run -wait} err
puts $err
sim dut none input/plot.cir
set job [lindex [sim run -wait] 0]
sim export $job out/final.raw -format raw
