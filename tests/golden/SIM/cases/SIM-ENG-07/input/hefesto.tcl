# SIM-ENG-07: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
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
sim engine reset
sim dut none input/bad01.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad02.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad03.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad04.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad05.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad06.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad07.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad08.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad09.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad10.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad11.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad12.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad13.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad14.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad15.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad16.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad17.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad18.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad19.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad20.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad21.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad22.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad23.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad24.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad25.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad26.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad27.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad28.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad29.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad30.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad31.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad32.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad33.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad34.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad35.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad36.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad37.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad38.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad39.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad40.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad41.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad42.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad43.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad44.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad45.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad46.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad47.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad48.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad49.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
sim dut none input/bad50.cir
catch {sim run -wait}
sim dut none input/div.cir
lappend jobs [lindex [sim run -wait] 0]
# the compared files (values.csv, exit.csv, messages.txt, raw files): the reference runs
sim testbench new ref1
sim dut none input/bad01.cir
set job [hv_run bad01]
sim dut none input/bad02.cir
set job [hv_run bad02]
sim dut none input/bad03.cir
set job [hv_run bad03]
sim dut none input/bad04.cir
set job [hv_run bad04]
sim dut none input/bad05.cir
set job [hv_run bad05]
sim dut none input/bad06.cir
set job [hv_run bad06]
sim dut none input/bad07.cir
set job [hv_run bad07]
sim dut none input/bad08.cir
set job [hv_run bad08]
sim dut none input/bad09.cir
set job [hv_run bad09]
sim dut none input/bad10.cir
set job [hv_run bad10]
sim dut none input/bad11.cir
set job [hv_run bad11]
sim dut none input/bad12.cir
set job [hv_run bad12]
sim dut none input/bad13.cir
set job [hv_run bad13]
sim dut none input/bad14.cir
set job [hv_run bad14]
sim dut none input/bad15.cir
set job [hv_run bad15]
sim dut none input/bad16.cir
set job [hv_run bad16]
sim dut none input/bad17.cir
set job [hv_run bad17]
sim dut none input/bad18.cir
set job [hv_run bad18]
sim dut none input/bad19.cir
set job [hv_run bad19]
sim dut none input/bad20.cir
set job [hv_run bad20]
sim dut none input/bad21.cir
set job [hv_run bad21]
sim dut none input/bad22.cir
set job [hv_run bad22]
sim dut none input/bad23.cir
set job [hv_run bad23]
sim dut none input/bad24.cir
set job [hv_run bad24]
sim dut none input/bad25.cir
set job [hv_run bad25]
sim dut none input/bad26.cir
set job [hv_run bad26]
sim dut none input/bad27.cir
set job [hv_run bad27]
sim dut none input/bad28.cir
set job [hv_run bad28]
sim dut none input/bad29.cir
set job [hv_run bad29]
sim dut none input/bad30.cir
set job [hv_run bad30]
sim dut none input/bad31.cir
set job [hv_run bad31]
sim dut none input/bad32.cir
set job [hv_run bad32]
sim dut none input/bad33.cir
set job [hv_run bad33]
sim dut none input/bad34.cir
set job [hv_run bad34]
sim dut none input/bad35.cir
set job [hv_run bad35]
sim dut none input/bad36.cir
set job [hv_run bad36]
sim dut none input/bad37.cir
set job [hv_run bad37]
sim dut none input/bad38.cir
set job [hv_run bad38]
sim dut none input/bad39.cir
set job [hv_run bad39]
sim dut none input/bad40.cir
set job [hv_run bad40]
sim dut none input/bad41.cir
set job [hv_run bad41]
sim dut none input/bad42.cir
set job [hv_run bad42]
sim dut none input/bad43.cir
set job [hv_run bad43]
sim dut none input/bad44.cir
set job [hv_run bad44]
sim dut none input/bad45.cir
set job [hv_run bad45]
sim dut none input/bad46.cir
set job [hv_run bad46]
sim dut none input/bad47.cir
set job [hv_run bad47]
sim dut none input/bad48.cir
set job [hv_run bad48]
sim dut none input/bad49.cir
set job [hv_run bad49]
sim dut none input/bad50.cir
set job [hv_run bad50]
sim dut none input/div.cir
set job [hv_run div]
catch {sim export $job out/div.raw -format raw}
hv_put v_out [hv_at $job v(out) 0 re]
hv_close
