# LEG-PL-27: a use of blk locked with lock, bbox (10,0)-(20,10); box (5,0)-(15,10); plow right (Q-LEGACY-57, ON)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {select cell blk_0}
probe {lock}
probe {select clear}
probe {box 5 0 15 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
