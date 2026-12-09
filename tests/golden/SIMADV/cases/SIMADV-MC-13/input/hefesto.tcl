# SIMADV-MC-13: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# iPadOS only (M14).
set f [open out/values.csv w]
puts $f name,value
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
