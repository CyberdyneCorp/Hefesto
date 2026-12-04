# TAPEOUT-FILL-DEN-10, Hefesto side (provisional: COMMANDS, task 9.1, fixes the syntax).
# The built-in gf180mcu rule set as a hefesto.density/1 rule list.
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
cd [file join [file dirname [info script]]]
density rules gf180mcuD -json ../rules.json
quit -noprompt
