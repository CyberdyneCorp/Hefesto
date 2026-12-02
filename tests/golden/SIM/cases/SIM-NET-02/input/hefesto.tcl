# SIM-NET-02: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim dut layout inv -parasitics none
sim deck write out/deck-none.spice
sim dut layout inv -parasitics c
sim deck write out/deck-c.spice
sim dut layout inv -parasitics rc
sim deck write out/deck-rc.spice
