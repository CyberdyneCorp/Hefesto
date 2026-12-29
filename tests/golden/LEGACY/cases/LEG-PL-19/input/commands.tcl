# LEG-PL-19: plow boundary (10,0)-(40,20); metal1 at x 2..5 left of it and 12..15; box (0,0)-(20,20); plow right (Q-LEGACY-99 verify)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 10 0 40 20}
probe {plow boundary}
probe {box 0 0 20 20}
probe {plow right}
probe {box values}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
