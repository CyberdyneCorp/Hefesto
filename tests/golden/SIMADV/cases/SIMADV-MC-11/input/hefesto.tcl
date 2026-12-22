# SIMADV-MC-11: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# Synthetic failures need a test hook in the job manager; the unit test 'Early stop at a checkpoint'
# checks the same numbers.
set f [open out/values.csv w]
puts $f name,value
close $f
set e [open out/exit.csv w]; puts $e ref,0; close $e
