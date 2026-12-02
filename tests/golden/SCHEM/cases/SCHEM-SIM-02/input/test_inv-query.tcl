proc file_texts {path} {
  set f [open $path]; set lines [split [read $f] \n]; close $f
  set out {}; set acc {}
  foreach line $lines {
    if {$acc eq {} && ![string match {T *} $line]} continue
    append acc $line \n
    if {[info complete $acc]} { lappend out [lindex $acc 1]; set acc {} }
  }
  return $out
}
proc shown {inst text} {
  if {[catch {xschem translate $inst $text} r]} { return "translate error: $r" }
  if {[regexp {^tcleval\((.*)\)$} $r -> body]} {
    if {[catch {uplevel #0 [list subst $body]} v]} { return "tcleval error: $v" }
    return $v
  }
  return $r
}
proc probe {label script} {
  set code [catch {uplevel #0 $script} r]
  puts "$label -> [list $code $r]"
}
xschem load /pdk/sky130A/libs.tech/xschem/sky130_tests/test_inv.sch
probe "annotate_op" {xschem annotate_op /work/out/test_inv.raw}
probe "raw loaded" {xschem raw loaded}
probe "raw sim_type" {xschem raw sim_type}
for {set i 0} {$i < [xschem get instances]} {incr i} {
  set name [xschem getprop instance $i name]
  puts "$name: [list [xschem translate $i {@spice_get_voltage}]] [list [xschem translate $i {@spice_get_current}]]"
}
foreach node {z[6] y[6] vcc} {
  probe "get_voltage $node" [list ngspice::get_voltage $node]
}
