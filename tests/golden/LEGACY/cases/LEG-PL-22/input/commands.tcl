# LEG-PL-22: poly (10,0)-(20,2), height 2, under ndiffusion (10,3)-(20,8); box (5,0)-(15,2); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 5 0 15 2}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
