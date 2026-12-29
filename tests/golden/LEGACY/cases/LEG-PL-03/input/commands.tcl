# LEG-PL-03: an nfet with contacts, plowed through the gate right, left, up and down (one copy each)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load fet_right
probe {box 6 -6 14 16}
probe {plow right}
probe {save fet_right_out}
load fet_left
probe {box 8 -6 16 16}
probe {plow left}
probe {save fet_left_out}
load fet_up
probe {box 0 -8 22 5}
probe {plow up}
probe {save fet_up_out}
load fet_down
probe {box 0 5 22 18}
probe {plow down}
probe {save fet_down_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
