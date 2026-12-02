# SIM-ENG-03: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new eng03
sim dut none input/noise.cir
set a [lindex [sim run -wait] 0]
sim engine reset
set b [lindex [sim run -wait] 0]
sim export $a out/noise-1.raw -format rawascii
