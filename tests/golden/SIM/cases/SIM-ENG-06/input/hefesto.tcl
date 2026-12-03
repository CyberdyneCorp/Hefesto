# SIM-ENG-06: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new eng06
sim dut none input/fatal.cir
catch {sim run -wait} err
puts $err
sim dut none input/div.cir
set job [lindex [sim run -wait] 0]
sim export $job out/div.raw -format raw
