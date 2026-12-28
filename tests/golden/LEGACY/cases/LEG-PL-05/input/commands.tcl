# LEG-PL-05: metal1 (10,0)-(13,20) and (20,0)-(23,20); plow boundary (0,-5)-(25,25); box (5,0)-(30,20); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 0 -5 25 25}
probe {plow boundary}
probe {box 5 0 30 20}
probe {plow right}
probe {box values}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
