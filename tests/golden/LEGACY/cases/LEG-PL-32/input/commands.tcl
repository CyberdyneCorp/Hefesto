# LEG-PL-32: tutorial tut3d, box from findlabel {Plow here}: plow right metal2, plow right metal1, plow nojogs then plow right, plow jogs then plow up (a fresh copy each)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load d1
probe {box 0 0 1 1}
probe {findlabel {Plow here}}
probe {plow right metal2}
probe {save d1_out}
load d2
probe {box 0 0 1 1}
probe {findlabel {Plow here}}
probe {plow right metal1}
probe {save d2_out}
load d3
probe {box 0 0 1 1}
probe {findlabel {Plow here}}
probe {plow nojogs}
probe {plow right}
probe {save d3_out}
load d4
probe {box 0 0 1 1}
probe {findlabel {Plow here}}
probe {plow jogs}
probe {plow up}
probe {save d4_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
