# SIM-ENG-02: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
file mkdir home
set f [open home/.spiceinit w]; puts $f {set ngbehavior=ps}; close $f
set f [open .spiceinit w]; puts $f {set ngbehavior=ps}; close $f
set env(HOME) [file normalize home]
sim testbench new eng02
sim pdk sky130A
sim dut none input/inv.cir
set job [lindex [sim run -wait] 0]
sim export $job out/inv.raw -format raw
