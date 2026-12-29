# LEG-PL-26: a use of sub (a metal1 wire) rotated 90 degrees, edited in place; the wire selected; plow selection right 4 (Q-LEGACY-55 verify)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load top
probe {box 47 0 50 20}
probe {select cell sub_0}
probe {edit}
probe {box 47 0 50 20}
probe {select area metal1}
probe {plow selection right 4}
probe {box values}
probe {save sub}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
