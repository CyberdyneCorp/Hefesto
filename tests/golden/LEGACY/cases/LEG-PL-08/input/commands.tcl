# LEG-PL-08: metal1 (0,0)-(3,10) and a metal1 triangle painted with splitpaint in (10,0)-(20,10); box (-2,0)-(14,10); plow right (Q-LEGACY-50 verify: Magic's exit status is recorded)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 10 0 20 10}
probe {splitpaint ne metal1}
probe {box -2 0 14 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
