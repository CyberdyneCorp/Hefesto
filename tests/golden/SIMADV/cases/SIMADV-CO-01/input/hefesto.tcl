# SIMADV-CO-01: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new co1
sim pdk sky130A
set e [open out/exit.csv w]
puts $e sec_tt,[expr {[lsearch [sim corners list] tt*] >= 0 ? 0 : 1}]
puts $e sec_ss,[expr {[lsearch [sim corners list] ss*] >= 0 ? 0 : 1}]
puts $e sec_ff,[expr {[lsearch [sim corners list] ff*] >= 0 ? 0 : 1}]
puts $e sec_sf,[expr {[lsearch [sim corners list] sf*] >= 0 ? 0 : 1}]
puts $e sec_fs,[expr {[lsearch [sim corners list] fs*] >= 0 ? 0 : 1}]
close $e
set m [open out/messages.txt w]; close $m
