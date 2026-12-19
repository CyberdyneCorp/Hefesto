# SIMADV-MC-01: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new seeds
set f [open out/values.csv w]
puts $f name,value
sim mc set -mode mismatch -runs 100000 -seed 1
puts $f "s_1_0,[sim mc seed 0]"
puts $f "s_1_1,[sim mc seed 1]"
puts $f "s_1_2,[sim mc seed 2]"
puts $f "s_1_99,[sim mc seed 99]"
sim mc set -mode mismatch -runs 100000 -seed 42
puts $f "s_42_0,[sim mc seed 0]"
puts $f "s_42_1,[sim mc seed 1]"
sim mc set -mode mismatch -runs 100000 -seed 2147483647
puts $f "s_2147483647_99999,[sim mc seed 99999]"
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
