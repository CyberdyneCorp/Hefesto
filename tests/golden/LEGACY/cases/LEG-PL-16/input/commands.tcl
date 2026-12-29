# LEG-PL-16: an m2contact between a metal1 and a metal2 wire; box (8,-2)-(16,6); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 8 -2 16 6}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
