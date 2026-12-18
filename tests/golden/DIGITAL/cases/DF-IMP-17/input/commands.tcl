# DF-IMP-17: `gds readonly true; gds read spm.gds; lef read -annotate spm.lef`: full cell: ports, port order, LEF properties, read-only flag of the top and subcells
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
random seed 1
if {[catch {
probe {drc off}
probe {lef datestamp 100}
probe {gds readonly true}
probe {gds read input/spm.gds}
probe {lef read input/spm.lef -annotate}
probe {cellname list writeable spm}
probe {cellname list writeable sky130_fd_sc_hd__decap_3}
probe {cellname list property spm}
probe {archive writeall full.mag}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
