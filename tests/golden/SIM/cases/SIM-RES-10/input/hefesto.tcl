# SIM-RES-10: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res10
sim dut none input/rc1.cir
set a [lindex [sim run -wait] 0]
sim export $a out/rc1.csv -format csv
sim dut none input/ac.cir
set b [lindex [sim run -wait] 0]
sim export $b out/ac-reim.csv -format csv -mode reim
sim export $b out/ac-dbphase.csv -format csv -mode dbphase
