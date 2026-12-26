# SIM-RES-11: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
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
sim testbench new res11
catch {sim import out/tran47.raw} r; puts $r
catch {sim import out/tran47a.raw} r; puts $r
catch {sim import out/acnopad.raw} r; puts $r
catch {sim import out/acpad.raw} r; puts $r
catch {sim import out/multi.raw} r; puts $r
catch {sim import out/trunc.raw} r; puts $r
# the compared files (values.csv, exit.csv, messages.txt, raw files): the reference runs
sim testbench new ref1
sim dut none input/tran47.cir
set job [hv_run tran47]
catch {sim export $job out/tran47.raw -format raw}
sim dut none input/tran47a.cir
set job [hv_run tran47a]
catch {sim export $job out/tran47a.raw -format rawascii}
sim dut none input/acnopad.cir
set job [hv_run acnopad]
catch {sim export $job out/acnopad.raw -format raw -unpadded}
sim dut none input/acpad.cir
set job [hv_run acpad]
catch {sim export $job out/acpad.raw -format raw}
sim dut none input/multi.cir
set job [hv_run multi]
catch {sim export $job out/multi.raw -format raw}
file copy -force out/tran47.raw out/trunc.raw
set f [open out/trunc.raw r+]; chan truncate $f 3000; close $f
catch {sim import out/trunc.raw} r; puts $r
hv_close
