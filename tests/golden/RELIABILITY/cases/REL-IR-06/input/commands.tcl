# REL-IR-06: min tech (restest): a VPWR metal1 strap of 3 stacked tiles with a load at its top and an isolated metal2 island with 2 loads; extract all, then extresist with simplify off and extout on: 3 strap resistors in the .res.ext; the island is REL-IR-003's
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
if {[catch {
tech load input/restest -noprompt
drc off
load strap
probe {extract all}
probe {extresist simplify off}
probe {extresist extout on}
probe {extresist all}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
