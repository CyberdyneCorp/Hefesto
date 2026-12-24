# TAPEOUT-SHUTTLE-06: Magic's GDS and LEF of the assembled top (the package views Hefesto writes in R2).
# LEF first: Magic's `gds write` maps the label text in place (ui_in[0] -> ui_in_0_, calmaOutStringRecord),
# which Hefesto does not replicate (Q-MASK-208), so a LEF written after it would carry the mapped pin names.
tech load shuttle130.tech -noprompt
puts "tech [tech name]"
load tt_um_hefesto_inv
lef write tt_um_hefesto_inv
gds datestamp 0
gds write tt_um_hefesto_inv
quit -noprompt
