# SIMADV-MEAS-06: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# The statistics of a value table without simulation: checked by tests/unit/sim/meas/stats_test.cpp;
# a run set of these values needs the engine.
set f [open out/values.csv w]
puts $f name,value
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
