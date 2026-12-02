# SIM-NET-01: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net01
load inv
extract all
box 0 30 4 34
paint metal1
sim dut layout inv -parasitics c
sim bind in in
sim bind out out
sim bind GND! 0
sim bind VDD! vdd
sim source Vdd vdd 0 dc 3.3 -supply
sim source Vin in 0 pulse 0 3.3 1n 100p 100p 4n 8n
sim analysis add tran 10p 10n
sim deck write out/deck.spice
set job [lindex [sim run -wait] 0]
sim export $job out/tran.raw -format raw
