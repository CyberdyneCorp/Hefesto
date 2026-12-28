# LEG-PL-34: tutorial tut3g: plow straighten then plow right over {put box here}, and straighten left over it; tutorial tut3h: plow boundary over {put boundary here}, plow up over {put plow here} (reduced)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load g1
probe {plow straighten}
probe {box 0 0 1 1}
probe {findlabel {put box here}}
probe {plow right}
probe {save g1_out}
load g2
probe {box 0 0 1 1}
probe {findlabel {put box here}}
probe {straighten left}
probe {save g2_out}
load h1
probe {box 0 0 1 1}
probe {findlabel {put boundary here}}
probe {plow boundary}
probe {findlabel {put plow here}}
probe {plow up}
probe {box values}
probe {save h1_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
