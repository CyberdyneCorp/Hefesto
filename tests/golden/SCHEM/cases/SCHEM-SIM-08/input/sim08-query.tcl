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
probe "raw loaded (nothing)" {xschem raw loaded}
probe "raw rawfile (nothing)" {xschem raw rawfile}
probe "raw vars (nothing)" {xschem raw vars}
probe "raw value (nothing)" {xschem raw value v(out) 0}
probe "raw_read dc" {xschem raw_read /work/out/sim08.raw dc}
probe "raw loaded" {xschem raw loaded}
probe "raw rawfile" {xschem raw rawfile}
probe "raw sim_type" {xschem raw sim_type}
probe "raw vars" {xschem raw vars}
probe "raw datasets" {xschem raw datasets}
probe "raw points" {xschem raw points}
probe "raw points 0" {xschem raw points 0}
probe "raw list" {xschem raw list}
probe "raw index v(out)" {xschem raw index v(out)}
probe "raw index out" {xschem raw index out}
probe "raw index nosuch" {xschem raw index nosuch}
probe "raw points 1" {xschem raw points 1}
probe "raw points 2" {xschem raw points 2}
probe "raw points 3" {xschem raw points 3}
probe "raw values v(out)" {xschem raw values v(out)}
probe "raw values v(out) 1" {xschem raw values v(out) 1}
probe "raw values v(out) -1" {xschem raw values v(out) -1}
probe "raw value v(out) 2" {xschem raw value v(out) 2}
probe "raw value v(out) 2 1" {xschem raw value v(out) 2 1}
probe "raw value V(OUT) 4" {xschem raw value V(OUT) 4}
probe "raw value v(out) 99" {xschem raw value v(out) 99}
probe "raw value nosuch 0" {xschem raw value nosuch 0}
probe "raw frob" {xschem raw frob}
probe "raw_read (no file)" {xschem raw_read}
probe "raw_read op" {xschem raw_read /work/out/sim08.raw op}
probe "raw sim_type" {xschem raw sim_type}
probe "raw points" {xschem raw points}
probe "raw value v(out) 0" {xschem raw value v(out) 0}
probe "raw_read (no type)" {xschem raw_read /work/out/sim08.raw}
probe "raw sim_type" {xschem raw sim_type}
probe "raw_read missing" {xschem raw_read /work/out/missing.raw}
probe "raw loaded" {xschem raw loaded}
probe "raw_clear" {xschem raw_clear}
probe "raw loaded" {xschem raw loaded}
probe "raw rawfile" {xschem raw rawfile}
