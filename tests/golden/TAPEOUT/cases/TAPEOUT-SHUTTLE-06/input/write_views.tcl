# TAPEOUT-SHUTTLE-06: Magic's GDS and LEF of the assembled top (the package views Hefesto writes in R2).
tech load shuttle130.tech -noprompt
puts "tech [tech name]"
load tt_um_hefesto_inv
gds datestamp 0
gds write tt_um_hefesto_inv
lef write tt_um_hefesto_inv
# Informative probes for the capture log (logs/, not compared); they run after the writes.
foreach probe {{cif ostyle} {select top cell} {what -list} {cif write diag_probe} {save diag_probe}} {
    catch {uplevel #0 $probe} result
    puts stderr "probe {$probe}: $result"
}
quit -noprompt
