# LEG-PL-15: an nfet with poly above and below and a diffusion stub left of the gate; box (8,-6)-(16,16); plow right
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 8 -6 16 16}
probe {plow right}
probe {save out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
