# LEG-PL-24: a Z-shaped and a C-shaped metal1 jog; straighten left, right and up (one copy each)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load z_left
probe {box -2 -2 32 25}
probe {straighten left}
probe {save z_left_out}
load z_right
probe {box -2 -2 32 25}
probe {straighten right}
probe {save z_right_out}
load z_up
probe {box -2 -2 32 25}
probe {straighten up}
probe {save z_up_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
