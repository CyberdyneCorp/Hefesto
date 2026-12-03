# SIM-NET-07: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim pdk sky130A
sim corner
set f [open out/deck-sky130A.spice w]; puts $f [sim deck]; close $f
sim pdk gf180mcuD
sim corner
set f [open out/deck-gf180mcuD.spice w]; puts $f [sim deck]; close $f
sim pdk sg13g2
sim corner
set f [open out/deck-sg13g2.spice w]; puts $f [sim deck]; close $f
