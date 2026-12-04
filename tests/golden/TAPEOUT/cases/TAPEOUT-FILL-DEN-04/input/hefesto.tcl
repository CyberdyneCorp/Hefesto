# TAPEOUT-FILL-DEN-04, Hefesto side (provisional: COMMANDS, m13-tapeout-fill task 9.1, fixes the syntax).
# density check of the input; the report files go to the work directory (chip.check_density.log).
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
cd [file join [file dirname [info script]]]
density check chip.gds -o ..
quit -noprompt
