# TAPEOUT-FILL-10, Hefesto side (m13-tapeout-fill task 9.1 syntax).
# density check of the input; the report files go to the work directory (chip.json).
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
density check input/chip.gds -o .
quit -noprompt
