# SIM-NET-06: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net06
sim source Vp p 0 pulse 0 1 1n 100p 100p 2n 5n
sim source Vs s 0 sin 0.5 1 100meg 1n 1e7 45
sim source Vw w 0 pwl 0 0 1n 1 2n 0.5 3n 0
sim source Va a 0 dc 0.9 ac 1 0
catch {sim source Vx x 0 pwl 0 0 1n} err
puts $err
puts [sim deck]
