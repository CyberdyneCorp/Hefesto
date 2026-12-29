# LEG-PL-21: 40 metal1 wires 47 wide at spacing 3 (2000 units); the first plowed right by 10 (box (-2,0)-(10,10))
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box -2 0 10 10}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
