foreach cmd {snapshot_tech snapshot_selection release istream_size istream_read ostream_write} {
    catch {hefesto::plugin::$cmd snapshot1}
    catch {hefesto::plugin::$cmd istream99 12}
}
catch {hefesto::plugin::snapshot_paint snapshot1 1 m1 {1 2 3}}
catch {hefesto::plugin::snapshot_cell_info snapshot1 -1}
set s [hefesto::plugin::snapshot_open]
catch {hefesto::plugin::snapshot_cell_info $s 18446744073709551615}
catch {hefesto::plugin::snapshot_cell_info $s -7}
catch {hefesto::plugin::snapshot_paint $s 999 nosuchlayer}
hefesto::plugin::release $s
catch {hefesto::plugin::release $s}
