# TAPEOUT-FILL-DEN-07, Hefesto side (m13-tapeout-fill task 9.1 syntax).
# density check of the input; the report files go to the work directory (chip1000.json, chip1700.json).
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
tech load input/pdk/ihp-sg13g2/libs.tech/magic/ihp-sg13g2.tech -noprompt
density check input/chip1000.gds input/chip1700.gds -o .
quit -noprompt
