# SIMADV-MEAS-07: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# Yield of a 100-sample run set needs the engine; tests/unit/sim/meas/stats_test.cpp checks the bits.
set f [open out/values.csv w]
puts $f name,value
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
