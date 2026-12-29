# LEG-PL-17: a point label at (11,5) on metal1 (10,0)-(13,20); box (5,0)-(20,20); plow right, then the same with plow straighten (Q-LEGACY-104, ON)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load l1
probe {box 5 0 20 20}
probe {plow right}
probe {save l1_out}
load l2
probe {plow straighten}
probe {box 5 0 20 20}
probe {plow right}
probe {save l2_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
