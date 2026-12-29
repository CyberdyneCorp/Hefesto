# LEG-PL-07: a jogged vertical metal1 wire: straighten left over the jog; plow straighten then a plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load j1
probe {box -2 0 8 20}
probe {straighten left}
probe {save j1_out}
load j2
probe {plow straighten}
probe {box -2 0 1 20}
probe {plow right}
probe {save j2_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
