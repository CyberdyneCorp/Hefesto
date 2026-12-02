# TAPEOUT-SHUTTLE-02: the die area Magic reads from a Tiny Tapeout template DEF (DIEAREA -> FIXED_BBOX).
tech load shuttle130.tech -noprompt
puts "tech [tech name]"
def read tt_block_1x1_pg
load tt_um_template
set out [open die_area_1x1.txt w]
puts $out "tech [tech name]"
puts $out "def tt_block_1x1_pg.def"
puts $out "fixed_bbox [property FIXED_BBOX]"
puts $out "cif_scale_output [cif scale output]"
close $out
quit -noprompt
