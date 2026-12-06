# TAPEOUT-FILL-DEN-10, Hefesto side (m13-tapeout-fill task 9.1 syntax).
# The built-in gf180mcu rule set as a hefesto.density/1 rule list.
if {[catch {density rules} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: density is not implemented yet ($probe)"
}
density rules gf180mcuD -json rules.json
quit -noprompt
