# SIM-CMD-02: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new inv_tran
sim pdk sky130A
sim dut netlist input/inv.spice inv
sim bind A in
sim bind Y out
sim bind VPWR vdd
sim bind VGND 0
sim source Vdd vdd 0 dc 1.8 -supply
sim source Vin in 0 pulse 0 1.8 1n 100p 100p 5n 10n
sim analysis add tran 10p 20n
set j [lindex [sim run -wait] 0]
puts $j
puts [sim status $j]
sim export $j out/tb.raw -format raw
