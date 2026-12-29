# LEG-PL-14: a lone metal1 wire (10,-20)-(13,30); box (5,0)-(20,10); plow horizon 50, then plow jogs
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load w1
probe {plow horizon 50}
probe {box 5 0 20 10}
probe {plow right}
probe {save w1_out}
load w2
probe {plow jogs}
probe {box 5 0 20 10}
probe {plow right}
probe {save w2_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
