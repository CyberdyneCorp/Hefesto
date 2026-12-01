# MISC-PLOT-12: plot svg v under the Cairo display (-d XR), the layout window's drawing area sized to 512 x 484 first (Q-MISC-114 (a); the size recorded in area.txt): v.svg written for the whole window; compared on the root element, the file name and the numeric width and height (svg-shape)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
if {[catch {
tech load input/plottest -noprompt
load top
lassign [lindex [windowpositions] 0] x0 y0 x1 y1
set area "[expr {$x1 - $x0 + 1}] [expr {$y1 - $y0 + 1}]"
puts [list drawing-area $area]
set f [open area.txt w]; puts $f $area; close $f
box 0 0 100 100
probe {plot svg v}
probe {file exists v.svg}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
