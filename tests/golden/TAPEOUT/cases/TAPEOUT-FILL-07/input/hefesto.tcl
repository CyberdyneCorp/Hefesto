# TAPEOUT-FILL-07, Hefesto side (m13-tapeout-fill tasks 8.1, 8.2).
# The default (native) fill, the filled layout chip_filled.gds and its density report (chip.json).
if {[catch {fillgen recipe list} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: fillgen is not implemented yet ($probe)"
}
tech load input/pdk/ihp-sg13g2/libs.tech/magic/ihp-sg13g2.tech -noprompt
fillgen run input/chip.gds
load chip
gds write chip_filled
density check -o .
quit -noprompt
