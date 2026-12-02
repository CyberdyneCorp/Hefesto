# SIM-RES-06: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res06
sim dut layout buf
sim save default
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
sim export $j out/default.raw -format raw
sim testbench new res06
sim dut layout buf
sim save all
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
sim export $j out/all.raw -format raw
sim testbench new res06
sim dut layout buf
sim save all+currents
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
sim export $j out/all_currents.raw -format raw
sim testbench new res06
sim dut layout buf
sim save {v(out) v(in)}
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
sim export $j out/vout.raw -format raw
