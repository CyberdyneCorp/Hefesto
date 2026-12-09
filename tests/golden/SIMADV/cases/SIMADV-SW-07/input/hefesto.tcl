# SIMADV-SW-07: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# iPadOS only (M14): the desktop has no in-process engine to interrupt and resume.
set f [open out/values.csv w]
puts $f name,value
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
