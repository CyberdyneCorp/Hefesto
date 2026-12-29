# LEG-PL-33: tutorial tut3e: the metal1 under {select me} selected, plowed to the point {point here} (plow selection right 22); the same selection plowed down 5; tutorial tut3f: the tut3e use selected, plowed to {Point here} (plow selection right 69)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load e1
probe {box 0 0 1 1}
probe {findlabel {select me}}
probe {select area metal1}
probe {plow selection right 22}
probe {box values}
probe {save e1_out}
load e2
probe {box 0 0 1 1}
probe {findlabel {select me}}
probe {select area metal1}
probe {plow selection down 5}
probe {box values}
probe {save e2_out}
load tut3f
probe {box 3 -6 50 15}
probe {select cell tut3e_0}
probe {plow selection right 69}
probe {box values}
probe {save f_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
