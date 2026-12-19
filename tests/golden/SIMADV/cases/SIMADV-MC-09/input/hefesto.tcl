# SIMADV-MC-09: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new seeded
sim dut none input/seeded.cir
sim mc set -mode process -runs 1
catch {sim mc run -wait}
set e [open out/exit.csv w]; puts $e seeded,0; puts $e statfunc,0; close $e
set m [open out/messages.txt w]; close $m
