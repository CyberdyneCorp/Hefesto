# SIM-ENG-05: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new eng05
sim dut none input/rc1.cir
set job [sim run]
while {[lindex [sim status $job] 1] < 0.3 && [lindex [sim status $job] 0] ni {completed failed cancelled}} {after 1}
sim cancel $job
after 2000
puts [sim status $job]
