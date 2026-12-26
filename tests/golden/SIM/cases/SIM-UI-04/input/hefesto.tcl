# SIM-UI-04: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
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
addpath input
tech load input/restest -noprompt
drc off
load buf
proc hv_dut {deck file} {
  set f [open $deck]; set lines [split [read $f] \n]; close $f
  set end [lsearch -glob $lines {Xdut *}]
  set out [open $file w]; puts -nonewline $out [join [lrange $lines 1 [expr {$end - 1}]] \n]\n; close $out
}
sim testbench new ui04
sim dut layout buf
sim deck write out/dut-buf.spice
hv_dut out/dut-buf.spice out/buf.spice
sim save all
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
sim testbench new ui04
sim dut layout buf
sim save default
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
sim testbench new ui04
sim dut layout buf
sim save all+currents
sim analysis add tran 10p 5n
set j [lindex [sim run -wait] 0]
catch {sim probe inv_0/mid} r; puts $r
# the compared files (values.csv, exit.csv, messages.txt, raw files): the reference runs
sim testbench new ref1
sim pdk sky130A
if {[catch {sim corner tt}]} {hv_exit sky130 1} else {
sim dut none input/sky130.cir
set job [hv_run sky130]
catch {sim export $job out/sky130.raw -format raw}
}
hv_close
