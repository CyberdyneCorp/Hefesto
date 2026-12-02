# SIM-RES-12: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res12
sim dut none input/meas.cir
set j [lindex [sim run -wait] 0]
set f [open out/values.csv w]; puts $f name,value
puts $f tri_cross,[sim measure $j tran1 cross v(tri) 0.5 3]
puts $f tri_avg,[sim measure $j tran1 avg v(tri) 0 4n]
puts $f tri_rms,[sim measure $j tran1 rms v(tri) 0 4n]
puts $f out_avg,[sim measure $j tran1 avg v(out) 0 10n]
puts $f out_rms,[sim measure $j tran1 rms v(out) 0 10n]
puts $f tdelay,[sim measure $j tran1 delay v(in) 0.5 v(out) 0.5]
close $f
