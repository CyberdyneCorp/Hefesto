# TAPEOUT-FILL-08, Hefesto side (m13-tapeout-fill round 3 syntax).
# sky130 tiled fill of the input, then its output decompressed as input/reference.sh does.
if {[catch {fillgen status} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: fillgen is not implemented yet ($probe)"
}
tech load input/pdk/sky130A/libs.tech/magic/sky130A.tech -noprompt
gds read input/chip.gds
load chip
fillgen nofill add analog_blk_0
fillgen run input/chip.gds
set in [open input/chip_fill_pattern.gds.gz rb]
zlib push gunzip $in
set out [open fill_pattern.gds wb]
fcopy $in $out
close $in
close $out
quit -noprompt
