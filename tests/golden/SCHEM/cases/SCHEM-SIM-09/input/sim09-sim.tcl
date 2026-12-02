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
set_sim_defaults
set sim(spice,default) 2
set sim(spice,2,fg) 1
set ::done 0
proc sim09_done {} {
  probe "callback raw loaded" {xschem raw loaded}
  probe "callback raw_read" {xschem raw_read /work/out/sim09.raw op}
  probe "callback v(out)" {xschem raw value v(out) 0}
  set ::done 1
}
xschem load /work/input/sim09.sch
probe "netlist" {xschem netlist}
probe "simulate" {xschem simulate sim09_done}
if {!$::done} { after 60000 {set ::done timeout}; vwait ::done }
puts "callback done: $::done"
probe "after raw loaded" {xschem raw loaded}
probe "after raw sim_type" {xschem raw sim_type}
