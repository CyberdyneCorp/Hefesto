# SIM-UI-05: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new ui05
sim dut layout inv
sim bind in in
sim bind out out
sim bind GND! 0
sim bind VDD! vdd
sim source Vdd vdd 0 dc 3.3 -supply
sim source Vin in 0 dc 0
sim analysis add op
set j [lindex [sim run -wait] 0]
sim annotate on $j
save inv
sim annotate off
