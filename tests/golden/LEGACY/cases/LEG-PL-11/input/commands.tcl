# LEG-PL-11: metal1 A (0,0)-(3,10), B (5,0)-(8,10), C (14,0)-(17,10); box (-2,0)-(5,10); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box -2 0 5 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
