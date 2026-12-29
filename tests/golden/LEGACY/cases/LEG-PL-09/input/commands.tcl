# LEG-PL-09: plow no, plow bogus, plow horizon, plow jogs
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
probe {plow no}
probe {plow bogus}
probe {plow horizon}
probe {plow jogs}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
