# SIM-RES-11: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res11
catch {sim import out/tran47.raw} r; puts $r
catch {sim import out/tran47a.raw} r; puts $r
catch {sim import out/acnopad.raw} r; puts $r
catch {sim import out/acpad.raw} r; puts $r
catch {sim import out/multi.raw} r; puts $r
catch {sim import out/trunc.raw} r; puts $r
