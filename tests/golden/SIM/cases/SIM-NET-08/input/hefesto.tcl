# SIM-NET-08: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new net08
sim dut netlist input/imported.spice top
puts [sim deck]
set f [open input/mylib.spice w]; puts $f {.include "$MYLIB/x.lib"}; close $f
catch {sim dut netlist input/mylib.spice top; sim deck} err
puts $err
