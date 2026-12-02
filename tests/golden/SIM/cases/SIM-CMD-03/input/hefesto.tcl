# SIM-CMD-03: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
set f [open out/values.csv w]; puts $f name,value
catch {sim analysis add tran 10ps 1n} r; puts $f n0,$r
catch {sim analysis add tran 20NS 1n} r; puts $f n1,$r
catch {sim analysis add tran 1meg 1n} r; puts $f n2,$r
catch {sim analysis add tran 1m 1n} r; puts $f n3,$r
catch {sim analysis add tran 1.8V 1n} r; puts $f n4,$r
catch {sim analysis add tran 1x 1n} r; puts $f n5,$r
close $f
