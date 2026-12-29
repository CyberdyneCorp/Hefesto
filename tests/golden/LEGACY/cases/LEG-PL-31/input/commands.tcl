# LEG-PL-31: plow, plow jogs 3, plow horizon 1 2, plow help extra, plow straighten x, plow horizon 2000000000, straighten, straighten bogus
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
probe {plow}
probe {plow jogs 3}
probe {plow horizon 1 2}
probe {plow help extra}
probe {plow straighten x}
probe {plow horizon 2000000000}
probe {straighten}
probe {straighten bogus}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
