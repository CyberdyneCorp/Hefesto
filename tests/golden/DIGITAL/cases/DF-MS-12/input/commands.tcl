# DF-MS-12: `top` with an abstract `spm` (`LEFview`), `extract all; ext2spice hierarchy on`: SPICE netlist compared with Hefesto's
proc probe {script} {
    set code [catch {uplevel #0 $script} result]
    puts [list $code $result]
    flush stdout
}
addpath input
random seed 1
if {[catch {
probe {drc off}
probe {lef read input/spm.lef}
probe {load top}
probe {box 0 0 0 0}
probe {getcell spm}
probe {identify u_spm}
probe {box -10um 76um 1um 78um}
probe {paint metal1}
probe {label vccd1 c metal1}
probe {box -10um 2um 1um 4um}
probe {paint metal1}
probe {label vssd1 c metal1}
probe {box -10um 30um 0.5um 31um}
probe {paint metal1}
probe {label in1 c metal1}
probe {box -10um 40um 0.5um 41um}
probe {paint metal1}
probe {label in2 c metal1}
probe {box 99.5um 40um 110um 41um}
probe {paint metal1}
probe {label out1 c metal1}
probe {extract all}
probe {ext2spice hierarchy on}
probe {ext2spice blackbox on}
probe {ext2spice format ngspice}
probe {ext2spice top}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
