# LEG-PL-25: poly, ndiffusion and metal1 side by side plowed right, left, up and down (one copy each)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load asym_right
probe {box -2 -2 4 22}
probe {plow right}
probe {save asym_right_out}
load asym_left
probe {box 18 -2 26 22}
probe {plow left}
probe {save asym_left_out}
load asym_up
probe {box -2 -4 25 6}
probe {plow up}
probe {save asym_up_out}
load asym_down
probe {box -2 14 25 24}
probe {plow down}
probe {save asym_down_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
