# DF-MS-14: `lef write ldo -hide` of the DF-MS-07 cell: LEF text compared with the package's `lef/ldo.lef`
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
probe {load ldo}
probe {box 3um 2um 17um 8um}
probe {paint metal2}
probe {box 0um 0um 20um 10um}
probe {paint li1}
probe {box 0um 8um 2um 10um}
probe {paint metal1}
probe {label VDD c metal1}
probe {port make 1}
probe {port use power}
probe {port class inout}
probe {box 0um 0um 2um 2um}
probe {paint metal1}
probe {label VSS c metal1}
probe {port make 2}
probe {port use ground}
probe {port class inout}
probe {box 0um 4um 1um 5um}
probe {paint metal1}
probe {label vref c metal1}
probe {port make 3}
probe {port use signal}
probe {port class input}
probe {box 19um 4um 20um 5um}
probe {paint metal1}
probe {label vout c metal1}
probe {port make 4}
probe {port use signal}
probe {port class output}
probe {save ldo}
probe {lef write ldo -hide}
} scriptError]} {
    puts [list script-error $scriptError]
    flush stdout
}
quit -noprompt
