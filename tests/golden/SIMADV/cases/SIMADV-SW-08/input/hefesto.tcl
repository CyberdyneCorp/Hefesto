# SIMADV-SW-08: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new store
sim dut none input/tb.cir
sim meas add r op op v(out)
sim meas expr r2 1.8 * 1000 / r - 1000
sim meas expr bad abs(r2 - 1012) * abs(r2 - 1310)
sim spec add bad min 1e-6
sim sweep add param:r2 lin 1k 1499 -points 500
set rs [sim runset run -wait]
set dir simulations/store/$rs
set f [open out/values.csv w]
puts $f name,value
puts $f keep,failing
set n 0
for {set k 0} {$k < 500} {incr k} { if {[file exists $dir/p$k/result.raw]} { puts $f raw_p$k,1; incr n } }
puts $f raw_count,$n
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
