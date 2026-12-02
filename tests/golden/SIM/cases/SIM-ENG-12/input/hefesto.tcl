# SIM-ENG-12: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new eng12
sim dut none input/osdi.cir
sim extra add {pre_osdi /x/mymodel.osdi}
catch {sim run -wait} err
puts $err
