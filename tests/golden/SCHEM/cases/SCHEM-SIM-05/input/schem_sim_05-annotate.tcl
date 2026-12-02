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
xschem load /work/out/schem_sim_05.sch
probe "annotate_op" {xschem annotate_op /work/out/schem_sim_05.raw}
probe "raw loaded" {xschem raw loaded}
for {set i 0} {$i < [xschem get instances]} {incr i} {
  set inst [xschem getprop instance $i name]
  if {[string match l* $inst]} continue
  set sym [xschem getprop instance $i cell::name]
  set path $libroot$sym
  if {![file exists $path]} { puts "$inst: no symbol file $sym"; continue }
  set j 0
  foreach t [file_texts $path] {
    incr j
    puts "$inst text $j: [list [shown $i $t]]"
  }
}
