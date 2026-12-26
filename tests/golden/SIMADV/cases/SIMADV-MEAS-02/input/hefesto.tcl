# SIMADV-MEAS-02: the Hefesto side (tools/golden/authoring/simadv_cases.py); writes the compared files under out/.
file mkdir out
# Each file is opened on its first row (a script may write one itself); hv_close creates the ones nobody wrote.
array set hv_files {values out/values.csv exits out/exit.csv messages out/messages.txt}
proc hv_channel {kind} {
  if {![info exists ::hv_$kind]} {
    set ::hv_$kind [open $::hv_files($kind) w]
    if {$kind eq "values"} { puts $::hv_values name,value }
  }
  return [set ::hv_$kind]
}
proc hv_put {name value} { puts [hv_channel values] "$name,$value" }
proc hv_exit {label code} { puts [hv_channel exits] "$label,$code" }
# hv_plot <job>: the job's last plot, the one ngspice's run leaves current (where an echoed expression is evaluated)
proc hv_plot {job} { lindex [sim plots $job] end }
proc hv_vec {job vec {mode mag}} { sim vector $job [hv_plot $job] $vec -mode $mode }
proc hv_at {job vec index {mode mag}} { lindex [hv_vec $job $vec $mode] $index }
proc hv_last {job vec} { lindex [hv_vec $job $vec] end }
# hv_levels <run set>: each point's level text, the fourth column of the run set's stored points.csv
proc hv_levels {rs} {
  set f [open [lindex [glob simulations/*/$rs/points.csv] 0]]
  set rows [lrange [split [string trim [read $f]] \n] 1 end]
  close $f
  lmap row $rows { lindex [split $row ,] 3 }
}
proc hv_log {label job} {
  if {$job eq "" || [catch {open sim/$job/log.txt} f]} { return }
  set work "[pwd]/"
  foreach line [split [read $f] \n] {
    if {![regexp {^[OE] (?:stdout |stderr )?(.*)$} $line -> text]} { continue }
    # the engine's answer to Hefesto's own preload of a descriptor OSDI module it was built without (R11-SIM-8)
    if {[regexp {^Error: (OSDI model '[^']*' is not built into this app|Library \S+\.osdi couldn't be loaded!)$} $text]
        || $text eq "Warning: OSDI libs have not been loaded successfully."} {
      continue
    }
    if {[regexp {^ *(Error|ERROR|error|Warning|warning)|[Tt]imestep too small|[Cc]ould not find|[Uu]nknown} $text]} {
      puts [hv_channel messages] "$label: [string map [list $work <work>/] $text]"
    }
  }
  close $f
}
# hv_run <label> ?<sim run option>...?: one run of the current testbench (exit.csv, messages.txt); the job id,
# empty when the deck was refused before a job started.
proc hv_run {label args} {
  set before [llength [sim jobs]]
  set code [catch {sim run -wait {*}$args}]
  set job [expr {[llength [sim jobs]] > $before ? [lindex [sim jobs] 0] : ""}]
  hv_exit $label [expr {$code ? 1 : 0}]
  hv_log $label $job
  return $job
}
proc hv_close {} {
  foreach kind {values exits messages} {
    if {[info exists ::hv_$kind] || ![file exists $::hv_files($kind)]} { close [hv_channel $kind] }
  }
}
sim testbench new m2
sim meas add h1_dcgain ac dcgain v(h1)
sim meas add h1_ugbw ac ugbw v(h1)
sim meas add h1_bw3db ac bw3db v(h1)
sim meas add h1_pm ac phase_margin v(h1)
sim meas add h1_gm ac gain_margin v(h1)
sim meas add h3_dcgain ac dcgain v(h3)
sim meas add h3_ugbw ac ugbw v(h3)
sim meas add h3_bw3db ac bw3db v(h3)
sim meas add h3_pm ac phase_margin v(h3)
sim meas add h3_gm ac gain_margin v(h3)
set f [hv_channel values]
set job [sim import input/ac.raw]
set ev [sim meas eval $job]
set v [dict get $ev h1_dcgain]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_dcgain,$v"
set v [dict get $ev h1_ugbw]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_ugbw,$v"
set v [dict get $ev h1_bw3db]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_bw3db,$v"
set v [dict get $ev h1_pm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_pm,$v"
set v [dict get $ev h1_gm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h1_gm,$v"
set v [dict get $ev h3_dcgain]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_dcgain,$v"
set v [dict get $ev h3_ugbw]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_ugbw,$v"
set v [dict get $ev h3_bw3db]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_bw3db,$v"
set v [dict get $ev h3_pm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_pm,$v"
set v [dict get $ev h3_gm]; if {[string match novalue* $v]} { set v novalue }; puts $f "h3_gm,$v"
hv_exit ref 0
hv_close
