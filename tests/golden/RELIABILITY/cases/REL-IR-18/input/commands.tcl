# REL-IR-18: sky130A: a VPWR strap of two stacked metal1 tiles with a via1 to metal2; extract all, then extresist with simplify off and extout on: resistor count, values, widths and cut counts in the .res.ext
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
random seed 1
if {[catch {
drc off
load strap18
probe {extract all}
probe {extresist simplify off}
probe {extresist extout on}
probe {extresist all}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
