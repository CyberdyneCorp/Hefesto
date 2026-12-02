# SIM-NET-11: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net11
catch {sim dut none input/noan.cir; sim run -wait} err
puts $err
sim dut none input/rc1.cir
set job [lindex [sim run -wait] 0]
sim export $job out/rc1.raw -format raw
