# SIM-RES-09: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim dut none input/op-bin.cir
set j [lindex [sim run -wait] 0]
sim export $j out/op-bin.raw -format raw
sim dut none input/op-ascii.cir
set j [lindex [sim run -wait] 0]
sim export $j out/op-ascii.raw -format rawascii
sim dut none input/tran-bin.cir
set j [lindex [sim run -wait] 0]
sim export $j out/tran-bin.raw -format raw
sim dut none input/tran-ascii.cir
set j [lindex [sim run -wait] 0]
sim export $j out/tran-ascii.raw -format rawascii
sim dut none input/ac-bin.cir
set j [lindex [sim run -wait] 0]
sim export $j out/ac-bin.raw -format raw
sim dut none input/ac-ascii.cir
set j [lindex [sim run -wait] 0]
sim export $j out/ac-ascii.raw -format rawascii
