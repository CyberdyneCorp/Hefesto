# SIM-NET-03: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net03
sim dut layout buf
sim save all
sim bind A in
sim bind Y out
sim bind GND! 0
sim bind VDD! vdd
sim source Vdd vdd 0 dc 3.3 -supply
sim source Vin in 0 pulse 0 3.3 1n 100p 100p 4n 8n
sim analysis add tran 10p 10n
set job [lindex [sim run -wait] 0]
set f [open out/vectors.txt w]; puts $f [join [lsort [sim vectors $job tran1]] \n]; close $f
