# SIM-ENG-15: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
set f [open out/engine.txt w]; puts $f [sim engine]; close $f
