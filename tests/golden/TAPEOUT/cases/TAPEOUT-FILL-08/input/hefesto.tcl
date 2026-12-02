# TAPEOUT-FILL-08, Hefesto side (provisional: COMMANDS, m13-tapeout-fill task 9.1, fixes the syntax).
# sky130 tiled fill of the input, then its output decompressed as input/reference.sh does.
if {[catch {fillgen status} probe] && [regexp {invalid command name|NOTIMPL} $probe]} {
    error "CMD-DISPATCH-001: fillgen is not implemented yet ($probe)"
}
cd [file join [file dirname [info script]]]
fillgen nofill add analog_blk_0
fillgen run chip.gds
set in [open chip_fill_pattern.gds.gz rb]
set data [zlib gunzip [read $in]]
close $in
set out [open ../fill_pattern.gds wb]
puts -nonewline $out $data
close $out
quit -noprompt
