// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The harness's Tcl. Owner: HARNESS.

#include "tcl_scripts.hpp"

#include <string_view>

namespace hefesto::plugin_test {
namespace {

// Records go to .hftest/results (results.hpp); the work folder is the
// session's working directory and project folder, so every path is relative.
constexpr std::string_view kPrelude = R"tcl(# hefesto-plugin-test prelude (src/sdk/harness/tcl_scripts.cpp)
namespace eval ::hftest {
    variable results .hftest/results
    variable diagnostics .hftest/diagnostics.jsonl
    variable count 0
    variable mark 0
}
# Writes to a file channel. hefesto-cli replaces `puts` with its console
# command, which forwards other channels to Tcl's own puts
# (::hefesto::tcl_puts) through a list it parses again, and that list
# quoting splits a string holding a vertical tab or a form feed; so file
# writes call Tcl's puts directly where it exists.
proc ::hftest::write {args} {
    if {[llength [info commands ::hefesto::tcl_puts]]} {
        return [::hefesto::tcl_puts {*}$args]
    }
    return [puts {*}$args]
}
proc ::hftest::record {args} {
    set fields {}
    foreach field $args {
        lappend fields [string map [list \\ \\\\ \t \\t \n \\n \r \\r] $field]
    }
    set channel [open $::hftest::results a]
    fconfigure $channel -translation lf -encoding utf-8
    ::hftest::write $channel [join $fields \t]
    close $channel
}
# Where the assertion is: the line of the test file that called it (the
# test file is sourced by .hftest/run.tcl, so its frames carry its lines).
proc ::hftest::where {} {
    set frame [info frame -2]
    if {[dict exists $frame line] && [dict get $frame type] ne "proc"} {
        return "line [dict get $frame line]"
    }
    return ""
}
proc ::hftest::offset {} {
    if {[file exists $::hftest::diagnostics]} {
        return [file size $::hftest::diagnostics]
    }
    return 0
}
proc ::hftest::next {} { return [incr ::hftest::count] }
proc expect_ok {script} {
    set n [::hftest::next]
    set where [::hftest::where]
    if {[catch {uplevel 1 $script} message]} {
        ::hftest::record fail $n $where expect_ok "expected success, got the error: $message"
    } else {
        ::hftest::record pass $n $where expect_ok
    }
    return
}
proc expect_result {value script} {
    set n [::hftest::next]
    set where [::hftest::where]
    if {[catch {uplevel 1 $script} result]} {
        ::hftest::record fail $n $where expect_result "expected the result `$value`, got the error: $result"
    } elseif {$result ne $value} {
        ::hftest::record fail $n $where expect_result "expected the result `$value`, got `$result`"
    } else {
        ::hftest::record pass $n $where expect_result
    }
    return
}
# A failed command either raises a Tcl error or, as in Magic, reports an
# error diagnostic and returns: both count, judged after the session.
proc expect_error {code script} {
    set n [::hftest::next]
    set where [::hftest::where]
    set from [::hftest::offset]
    set caught [catch {uplevel 1 $script} message]
    ::hftest::record error $n $where $code $from [::hftest::offset] $caught $message
    return
}
# Saves <cell> under .hftest/layout/<n>/ without changing the edit cell
# (the saved copy keeps the cell's name, so Magic does not rename it).
proc expect_layout_equal {cell golden} {
    set n [::hftest::next]
    set where [::hftest::where]
    set dir [file join .hftest layout $n]
    file mkdir $dir
    if {[catch {::hftest::save_cell $cell [file join $dir $cell]} message]} {
        ::hftest::record fail $n $where expect_layout_equal "cannot save $cell: $message"
        return
    }
    ::hftest::record layout $n $where [file join $dir $cell.mag] $golden
    return
}
proc ::hftest::save_cell {cell path} {
    set previous [lindex [cellname list self] 0]
    load $cell
    save $path
    if {$previous ne "" && $previous ne $cell} {
        load $previous
    }
}
proc expect_diagnostics {golden} {
    set n [::hftest::next]
    set where [::hftest::where]
    set to [::hftest::offset]
    ::hftest::record diagnostics $n $where $golden $::hftest::mark $to
    set ::hftest::mark $to
    return
}
proc ::hftest::start {} {
    set ::hftest::mark [::hftest::offset]
    return
}
::hftest::start
)tcl";

constexpr std::string_view kRun = R"tcl(# hefesto-plugin-test: the test file, sourced so that assertions know their line
source )tcl";

constexpr std::string_view kEpilogue = R"tcl(# hefesto-plugin-test epilogue
::hftest::record end
)tcl";

// One fuzz batch. Inputs are byte strings (characters 0-255) written in
// binary; the corpus folder holds the inputs worth mutating again.
constexpr std::string_view kFuzz = R"tcl(# hefesto-plugin-test importer fuzz batch
namespace eval ::hffuzz {
    variable corpus {}
    variable seen [dict create]
    variable tokens [list , \n \r\n # - 0 1 -1 999999999999 1000000000 1000000001 metal1 polysilicon \
        layer,x1,y1,x2,y2 "\x00" "\xff" "    " , ,,,, 1e5 0x10 +5]
}
proc ::hffuzz::load_corpus {} {
    foreach path [lsort [glob -nocomplain -directory .hftest/corpus *]] {
        set channel [open $path rb]
        lappend ::hffuzz::corpus [read $channel]
        close $channel
    }
    if {[llength $::hffuzz::corpus] == 0} {
        lappend ::hffuzz::corpus ""
    }
}
proc ::hffuzz::pick {list} { lindex $list [expr {int(rand() * [llength $list])}] }
proc ::hffuzz::byte {} { format %c [expr {int(rand() * 256)}] }
proc ::hffuzz::mutate {input} {
    set n [string length $input]
    set at [expr {int(rand() * ($n + 1))}]
    switch [expr {int(rand() * 6)}] {
        0 { return [string replace $input $at $at [::hffuzz::byte]] }
        1 { return [string range $input 0 [expr {$at - 1}]][::hffuzz::byte][string range $input $at end] }
        2 { return [string replace $input $at [expr {$at + int(rand() * 8)}]] }
        3 { return [string range $input 0 [expr {$at - 1}]][::hffuzz::pick $::hffuzz::tokens][string range $input $at end] }
        4 {
            set chunk [string range $input $at [expr {$at + int(rand() * 32)}]]
            return [string range $input 0 [expr {$at - 1}]]$chunk$chunk[string range $input $at end]
        }
        default { return [::hffuzz::pick $::hffuzz::corpus]$input }
    }
}
proc ::hffuzz::keep {input signature} {
    if {[dict exists $::hffuzz::seen $signature] && rand() > 1.0 / 64} {
        return
    }
    dict set ::hffuzz::seen $signature 1
    if {[llength $::hffuzz::corpus] >= $::hffuzz::max_corpus} {
        return
    }
    lappend ::hffuzz::corpus $input
    set channel [open [format .hftest/corpus/%s-%06d $::hffuzz::batch [llength $::hffuzz::corpus]] wb]
    ::hftest::write -nonewline $channel $input
    close $channel
}
# The first error diagnostic the session wrote after byte `from` of the
# diagnostics file: a refused import reports one and returns, as in Magic.
proc ::hffuzz::first_error {from} {
    if {[::hftest::offset] == $from} {
        return ""
    }
    set channel [open $::hftest::diagnostics rb]
    seek $channel $from
    set text [read $channel]
    close $channel
    if {[regexp {"severity":"error","code":"([^"]*)"} $text -> code]} {
        return $code
    }
    return ""
}
proc ::hffuzz::run {format seed max_runs max_len max_corpus} {
    foreach name {format seed max_runs max_len max_corpus} {
        set ::hffuzz::$name [set $name]
    }
    set ::hffuzz::batch $seed
    ::hffuzz::load_corpus
    expr {srand($::hffuzz::seed)}
    load hffuzz_top
    set runs 0
    set accepted 0
    set refused 0
    while {$runs < $::hffuzz::max_runs} {
        set input [::hffuzz::mutate [::hffuzz::pick $::hffuzz::corpus]]
        set input [string range $input 0 [expr {$::hffuzz::max_len - 1}]]
        set channel [open .hftest/fuzz.input wb]
        ::hftest::write -nonewline $channel $input
        close $channel
        incr runs
        set from [::hftest::offset]
        set caught [catch {import -format $::hffuzz::format .hftest/fuzz.input} message]
        set error [::hffuzz::first_error $from]
        if {$caught || $error ne ""} {
            incr refused
            set signature refused
            regexp {[A-Z][A-Z0-9]*-[A-Z0-9]+-[0-9]+} "$error $message" signature
        } else {
            incr accepted
            set signature accepted
            undo
        }
        ::hffuzz::keep $input $signature
    }
    puts "fuzz batch $::hffuzz::batch: runs $runs accepted $accepted refused $refused corpus [llength $::hffuzz::corpus]"
    ::hftest::record stats $runs $accepted $refused [llength $::hffuzz::corpus]
    return
}
)tcl";

std::string quoted(std::string_view text) {
  std::string out = "{";
  out += text;
  out += "}";
  return out;
}

}  // namespace

std::string prelude_script(const std::string& work) {
  // Tcl caches the working directory per process: a second session in the
  // same process would resolve relative paths against the first one's.
  return "cd " + quoted(work) + "\n" + std::string{kPrelude};
}

std::string run_script(const std::string& test_file) { return std::string{kRun} + quoted(test_file) + "\n"; }

std::string epilogue_script() { return std::string{kEpilogue}; }

std::string fuzz_script(const FuzzBatch& batch) {
  std::string text{kFuzz};
  text += "::hffuzz::run " + quoted(batch.format) + " " + std::to_string(batch.seed) + " " +
          std::to_string(batch.max_runs) + " " + std::to_string(batch.max_len) + " " + std::to_string(batch.max_corpus) +
          "\n";
  return text;
}

}  // namespace hefesto::plugin_test
