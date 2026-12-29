# LEG-PL-20: a use of blk with bbox (10,0)-(20,10): box (5,0)-(14,10) (move 4) and (5,0)-(15,10) (move 5), plow right; a metal1 wire left of the unmoved use pushed into it (Q-LEGACY-97 verify)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
tech load input/scmos -noprompt
if {[catch {
load c1
probe {box 5 0 14 10}
probe {plow right}
probe {save c1_out}
load c2
probe {box 5 0 15 10}
probe {plow right}
probe {save c2_out}
load c3
probe {box -2 0 5 10}
probe {plow right}
probe {save c3_out}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
