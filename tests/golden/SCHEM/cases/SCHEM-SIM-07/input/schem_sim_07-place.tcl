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
  if {[string match {tcleval(*} $r]} {
    if {[catch {tclpropeval2 $r} v]} { return "tcleval error: $v" }
    return $v
  }
  return $r
}
proc probe {label script} {
  set code [catch {uplevel #0 $script} r]
  puts "$label -> [list $code $r]"
}
proc pins_of {path} {
  set f [open $path]; set t [read $f]; close $f
  set out {}
  foreach {all x1 y1 x2 y2 props} [regexp -all -inline -line {^B 5 (\S+) (\S+) (\S+) (\S+) \{(.*)} $t] {
    if {[regexp {name=([^ \}]+)} $props -> n]} {
      lappend out [list $n [expr {($x1 + $x2) / 2.0}] [expr {($y1 + $y2) / 2.0}]]
    }
  }
  return $out
}
proc net_of {kind pin} {
  set c [string toupper [string index $pin 0]]
  set map [expr {$kind eq "bip" ? {C c B b} : {D d G g}}]
  if {[dict exists $map $c]} { return [dict get $map $c] }
  return 0
}
set placed {}
set k 0
set libroot "/pdk/$env(PDK)/libs.tech/xschem/"
proc place {path kind name} {
  global k placed libroot
  set sym [string range $path [string length $libroot] end]
  set x [expr {$k * 400}]
  xschem instance $sym $x 0 0 0 "name=$name"
  foreach pin [pins_of $path] {
    lassign $pin n px py
    incr k
    xschem instance lab_pin.sym [expr {$x + $px}] $py 0 0 "name=l$k lab=[net_of $kind $n]"
  }
  incr k
  lappend placed [list $name $path]
  puts "placed $name $sym"
}
proc first_match {pattern} {
  global libroot
  set found [lsort [glob -nocomplain $libroot$pattern]]
  if {$found eq {}} { puts "no symbol matches $pattern"; return {} }
  return [lindex $found 0]
}
proc vectors_of {text} {
  set text [string map {\\ {}} $text]
  return [regexp -all -inline {@[A-Za-z0-9_.]+\[[A-Za-z0-9_]+\]} $text]
}

xschem clear force schematic
set n 0
foreach path [lsort [glob -nocomplain ${libroot}sky130_fd_pr/nfet_01v8.sym]] {
  if {[string match *10v0_asym* $path]} { puts "skipped [file tail $path]"; continue }
  incr n; place $path mos M$n
}
if {$n == 0} { puts "no symbol matches sky130_fd_pr/nfet_01v8.sym" }
set n 0
foreach path [lsort [glob -nocomplain ${libroot}sky130_fd_pr/npn_05v5*.sym]] {
  if {[string match *10v0_asym* $path]} { puts "skipped [file tail $path]"; continue }
  incr n; place $path bip Q$n
}
if {$n == 0} { puts "no symbol matches sky130_fd_pr/npn_05v5*.sym" }
set a [first_match */annotate_fet_params.sym]
if {$a ne {}} { xschem instance [string range $a [string length $libroot] end] 0 -400 0 0 "name=annot_M1 ref=M1"; puts "placed annot_M1 $a"; lappend placed [list annot_M1 $a] }
set a [first_match */annotate_bip_params.sym]
if {$a ne {}} { xschem instance [string range $a [string length $libroot] end] 0 -400 0 0 "name=annot_Q1 ref=Q1"; puts "placed annot_Q1 $a"; lappend placed [list annot_Q1 $a] }
xschem saveas /work/out/schem_sim_07.sch schematic
xschem load /work/out/schem_sim_07.sch
puts "netlist [xschem netlist]"
foreach p $placed {
  lassign $p inst path
  foreach t [file_texts $path] {
    foreach v [vectors_of [xschem translate $inst $t]] { puts "SAVE $v" }
  }
}
