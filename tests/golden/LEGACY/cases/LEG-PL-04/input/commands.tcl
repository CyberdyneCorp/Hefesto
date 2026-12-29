# LEG-PL-04: an S-shaped metal1 wire; box (-2,0)-(5,13); plow right with plow horizon 10, then with plow nojogs
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load s1
probe {plow horizon 10}
probe {box -2 0 5 13}
probe {plow right}
probe {save s1_out}
load s2
probe {plow nojogs}
probe {box -2 0 5 13}
probe {plow right}
probe {save s2_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
