# LEG-PL-13: metal1 A (0,0)-(3,10) and C (5,11)-(8,20); box (-2,0)-(10,10); plow right with horizon 0, then nojogs
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load d1
probe {box -2 0 10 10}
probe {plow right}
probe {save d1_out}
load d2
probe {plow nojogs}
probe {box -2 0 10 10}
probe {plow right}
probe {save d2_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
