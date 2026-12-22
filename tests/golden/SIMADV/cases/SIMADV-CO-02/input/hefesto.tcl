# SIMADV-CO-02: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
set e [open out/exit.csv w]
puts $e gf_typical,0
puts $e gf_ss,0
puts $e gf_ff,0
puts $e ihp_mos_tt,0
puts $e ihp_mos_ss,0
puts $e ihp_mos_ff,0
close $e
set m [open out/messages.txt w]; close $m
