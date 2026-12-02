# SIM-NET-05: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net05
sim pdk sky130A
sim dut netlist input/inv.spice inv
sim bind A in
sim bind Y out
sim bind VPWR vdd
sim source Vdd vdd 0 dc 1.8 -supply
sim source Vin in 0 pulse 0 1.8 1n 100p 100p 5n 10n
sim analysis add tran 10p 20n
sim deck write out/deck.spice
