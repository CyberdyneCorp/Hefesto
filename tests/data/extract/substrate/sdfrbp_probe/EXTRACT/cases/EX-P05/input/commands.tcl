# EX-P05: sky130 sdfrbp_1 alone: the substrate node name with extract do unique, no unique, and without the second VNB label (M7-R7-3 probe)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
random seed 1
if {[catch {
probe {drc off}
probe {load sky130_fd_sc_hd__sdfrbp_1}
probe {select clear}
probe {box 0 0 1 1}
file mkdir p1 p2 p3
probe {extract path p1}
probe {extract all}
probe {extract no unique}
probe {extract path p2}
probe {extract all}
probe {extract do unique}
probe {snap internal}
probe {box 2342 -1 2344 1}
probe {erase labels}
probe {box 0 0 1 1}
probe {extract path p3}
probe {extract all}
puts [list probe files [lsort [glob -nocomplain p1/*.ext p2/*.ext p3/*.ext]]]
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
