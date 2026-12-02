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
proc size_drawing_area {w width height} {
    set top [winfo toplevel $w]
    for {set i 0} {$i < 5} {incr i} {
        update
        set dw [expr {$width - [winfo width $w]}]
        set dh [expr {$height - [winfo height $w]}]
        if {$dw == 0 && $dh == 0} break
        wm geometry $top [expr {[winfo width $top] + $dw}]x[expr {[winfo height $top] + $dh}]
    }
    update
    return "[winfo width $w] [winfo height $w]"
}
set w [lindex [windownames layout] 0]
if {![winfo viewable $w]} {tkwait visibility $w}
set area [size_drawing_area $w 512 484]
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
