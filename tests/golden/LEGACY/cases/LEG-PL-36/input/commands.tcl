# LEG-PL-36: sky130A: 20 sky130_fd_sc_hd__inv_1 placed in a row and flattened, plowed left across the row; sky130_fd_sc_hd__inv_1 plowed right through its transistors; DRC count after each
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
random seed 1
if {[catch {
load row
box 0 0 0 0
for {set i 0} {$i < 20} {incr i} {
    getcell sky130_fd_sc_hd__inv_1
    set bb [box values]
    box [lindex $bb 2] [lindex $bb 1] [lindex $bb 2] [lindex $bb 1]
}
flatten rowflat
load rowflat
box -10 [lindex $bb 1] [expr {[lindex $bb 2] + 10}] [lindex $bb 3]
probe {plow left}
probe {save row_out}
probe {drc check}
probe {drc catchup}
probe {drc count total}
load sky130_fd_sc_hd__inv_1
set fb [property FIXED_BBOX]
set w [expr {[lindex $fb 2] - [lindex $fb 0]}]
box [expr {[lindex $fb 0] + $w / 3}] [lindex $fb 1] [expr {[lindex $fb 0] + $w / 2}] [lindex $fb 3]
probe {plow right}
probe {save inv_out}
probe {drc check}
probe {drc catchup}
probe {drc count total}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
