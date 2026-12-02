# SIM-ENG-07: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim engine reset
sim dut none input/bad01.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad02.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad03.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad04.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad05.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad06.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad07.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad08.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad09.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad10.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad11.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad12.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad13.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad14.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad15.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad16.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad17.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad18.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad19.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad20.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad21.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad22.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad23.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad24.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad25.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad26.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad27.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad28.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad29.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad30.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad31.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad32.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad33.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad34.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad35.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad36.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad37.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad38.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad39.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad40.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad41.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad42.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad43.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad44.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad45.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad46.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad47.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad48.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad49.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad50.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
