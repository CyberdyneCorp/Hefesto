# LEG-PL-02: two metal1 boxes 2 apart (rule 3); the left box plowed right by 7 (box (-2,0)-(7,10))
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box -2 0 7 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
