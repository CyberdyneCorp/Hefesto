# SIM-CMD-01: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new cmd01
sim dut none input/div.cir
set j [lindex [sim run -wait] 0]
catch {sim stat} r; puts $r
catch {sim s} r; puts $r
catch {sim frob} r; puts $r
catch {sim analysis add tran} r; puts $r
