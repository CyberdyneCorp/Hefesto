cells
cells -all -circuit1
cells -top 1
puts [readnet spice lib.spice]
puts [readnet lib.spice 1]
readlib spice cells.spice 7
readnet
readnet a b c d
writenet out.spice
ports -current
ports {-current inv}
property {-current nfet} tolerance {W 0.02}
equate classes {blk 0} {p q} {rpoly 1} {c n}
