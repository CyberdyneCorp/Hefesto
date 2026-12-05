# DF-IMP-16: `spm` fixture LEF read in creation mode (`lef read spm.lef`): abstract cell: box, ports (name, index, direction, use), obstruction paint, `LEFview`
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
probe {lef read input/spm.lef}
probe {cellname list writeable spm}
probe {cellname list property spm LEFview}
probe {archive writeall abstract.mag}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
