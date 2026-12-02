# SIM-UI-06: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui06
sim dut layout inv -parasitics rc
sim bind in in
sim bind out out
sim bind GND! 0
sim bind VDD! vdd
sim source Vdd vdd 0 dc 3.3 -supply
sim source Vin in 0 pulse 0 3.3 1n 100p 100p 4n 8n
sim analysis add tran 10p 10n
set j [lindex [sim run -wait] 0]
sim cursor a 7.5n
sim export $j out/rc.raw -format raw
