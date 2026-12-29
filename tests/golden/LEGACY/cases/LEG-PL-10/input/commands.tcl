# LEG-PL-10: scmos; *plow techshow rules.txt (the derived width and spacing rule tables)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
probe {box 0 0 1 1}
probe {*plow techshow rules.txt}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
