# LEG-PL-30: ihp-sg13g2 (pinned set); *plow techshow rules.txt
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
random seed 1
if {[catch {
probe {box 0 0 1 1}
probe {*plow techshow rules.txt}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
