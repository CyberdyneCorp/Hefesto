# LEG-PL-35: LEG-PL-17's layout with plow straighten; plow right, save a, undo, save b, redo, save c
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {plow straighten}
probe {box 5 0 20 20}
probe {plow right}
probe {save a}
probe {undo}
probe {save b}
probe {redo}
probe {save c}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
