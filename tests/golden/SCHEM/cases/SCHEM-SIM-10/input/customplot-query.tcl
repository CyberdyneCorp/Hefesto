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
set path /pdk/sky130A/libs.tech/xschem/sky130_tests/test_customplot.sch
xschem load $path
foreach f [lsort [glob -nocomplain -tails -directory /work/out *.raw]] { puts "raw file $f" }
probe "raw_read delay.raw" {xschem raw_read /work/out/delay.raw}
probe "raw list" {xschem raw list}
set j 0
foreach t [file_texts $path] {
  incr j
  puts "text $j: [list [shown -1 $t]]"
}
foreach n {131e-6 0 1 -2.5e-12 1e3 1.234567e9 abc {}} { probe "to_eng $n" [list to_eng $n] }
probe "tabulate" {tabulate "W,Del\n1,2.5e-9\n10,3e-9" ,}
