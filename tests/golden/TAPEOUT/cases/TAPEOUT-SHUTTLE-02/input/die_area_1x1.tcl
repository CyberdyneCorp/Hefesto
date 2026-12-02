# TAPEOUT-SHUTTLE-02: the die area Magic reads from a Tiny Tapeout template DEF (DIEAREA -> FIXED_BBOX).
# Every step is caught, so the script always reaches quit; a failed step is recorded as "error <step> <message>".
set out [open die_area_1x1.txt w]
proc step {name script} {
    global out
    puts stderr "step $name"
    if {[catch {uplevel #0 $script} result]} {
        puts $out "error $name $result"
        return ""
    }
    return $result
}
step tech {tech load shuttle130.tech -noprompt}
puts $out "tech [step name {tech name}]"
step def {def read tt_block_1x1_pg}
step load {load tt_um_template}
puts $out "def tt_block_1x1_pg.def"
puts $out "fixed_bbox [step property {property FIXED_BBOX}]"
puts $out "cif_scale_output [step scale {cif scale output}]"
close $out
quit -noprompt
