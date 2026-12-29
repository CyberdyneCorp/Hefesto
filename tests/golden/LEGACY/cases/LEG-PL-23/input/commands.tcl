# LEG-PL-23: ndiffusion (0,0)-(8,10) left of poly (10,-2)-(12,12); box (-2,0)-(11,10); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box -2 0 11 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
