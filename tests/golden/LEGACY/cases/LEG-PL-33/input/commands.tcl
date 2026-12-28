# LEG-PL-33: tutorial tut3e: the area under {select me} selected, the point at {point here}, plow selection; plow selection down 5; tutorial tut3f: the tut3e use selected, the point at {Point here}, plow selection
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load e1
probe {findlabel {select me}}
probe {select area}
probe {setpoint 27 6}
probe {plow selection}
probe {box values}
probe {save e1_out}
load e2
probe {findlabel {select me}}
probe {select area}
probe {plow selection down 5}
probe {box values}
probe {save e2_out}
load tut3f
probe {select cell tut3e_0}
probe {box 3 -6 50 15}
probe {setpoint 72 4}
probe {plow selection}
probe {box values}
probe {save f_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
