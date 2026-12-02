# TAPEOUT-SHUTTLE-06: Magic's GDS and LEF of the assembled top (the package views Hefesto writes in R2).
tech load shuttle130.tech -noprompt
puts "tech [tech name]"
load tt_um_hefesto_inv
puts "bbox [box values]"
gds datestamp 0
gds write tt_um_hefesto_inv
lef write tt_um_hefesto_inv
quit -noprompt
