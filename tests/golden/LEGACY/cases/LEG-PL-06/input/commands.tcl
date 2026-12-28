# LEG-PL-06: metal1 wires left and right of a use of blk; the area selected; plow selection right 10
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box -1 -1 29 11}
probe {select area}
probe {plow selection right 10}
probe {box values}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
