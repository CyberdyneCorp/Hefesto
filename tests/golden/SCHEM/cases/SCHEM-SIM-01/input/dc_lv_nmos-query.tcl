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
xschem load /pdk/ihp-sg13g2/libs.tech/xschem/sg13g2_tests/dc_lv_nmos.sch
probe "raw_read op" {xschem raw_read /work/out/dc_lv_nmos.raw op}
probe "raw loaded" {xschem raw loaded}
probe "raw rawfile" {xschem raw rawfile}
probe "raw sim_type" {xschem raw sim_type}
probe "raw vars" {xschem raw vars}
probe "raw datasets" {xschem raw datasets}
probe "raw points" {xschem raw points}
probe "raw points 0" {xschem raw points 0}
probe "raw list" {xschem raw list}
probe "op i(vd)" {xschem raw value i(vd) 0}
probe "op v(g)" {xschem raw value g 0}
probe "op values i(vd)" {xschem raw values i(vd)}
probe "raw_read dc" {xschem raw_read /work/out/dc_lv_nmos.raw dc}
probe "raw loaded" {xschem raw loaded}
probe "raw rawfile" {xschem raw rawfile}
probe "raw sim_type" {xschem raw sim_type}
probe "raw vars" {xschem raw vars}
probe "raw datasets" {xschem raw datasets}
probe "raw points" {xschem raw points}
probe "raw points 0" {xschem raw points 0}
probe "raw list" {xschem raw list}
probe "dc points 1" {xschem raw points 1}
probe "dc value i(vd) 10 2" {xschem raw value i(vd) 10 2}
probe "dc values i(vd) 3" {xschem raw values i(vd) 3}
probe "raw_clear" {xschem raw_clear}
probe "raw loaded" {xschem raw loaded}
