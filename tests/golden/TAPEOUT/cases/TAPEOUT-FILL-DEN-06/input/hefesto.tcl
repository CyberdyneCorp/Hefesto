# TAPEOUT-FILL-DEN-06, Hefesto side (m13-tapeout-fill task 9.1 syntax).
# density check of the input; the report files go to the work directory (chip.json).
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
tech load input/pdk/sky130A/libs.tech/magic/sky130A.tech -noprompt
density check input/chip.gds -rules sky130-precheck -o .
quit -noprompt
