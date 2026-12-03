# MISC-PLOT-21: Q-MISC-136: drc off; paint m1 over (0,0)-(100,10) (DRCCheckThis leaves checkpaint over it grown by the halo of one m1 spacing rule of 20); box -50 -50 150 60; plot pnm halo 100 (the image height follows the check area's bounding box with magic-compat ON)
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
if {[catch {
tech load input/plothalo -noprompt
load top
drc off
box 0 0 100 10
paint m1
box -50 -50 150 60
probe {plot pnm halo 100}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
