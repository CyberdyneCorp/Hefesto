# SIM-UI-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui04
sim dut layout buf
sim save all
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
sim testbench new ui04
sim dut layout buf
sim save default
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
sim testbench new ui04
sim dut layout buf
sim save all+currents
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
