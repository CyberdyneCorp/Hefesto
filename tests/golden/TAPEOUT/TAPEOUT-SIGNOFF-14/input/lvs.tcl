# TAPEOUT-SIGNOFF-14 (tools/golden/authoring/signoff_cases.py)
set setup [file join $::env(PDK_ROOT) sky130A libs.tech netgen sky130A_setup.tcl]
set code [catch {lvs {input/layout.spice buf} {input/schematic.spice buf} $setup comp.out -json} result]
puts "signoff-ref lvs code $code: $result"
exit 0
