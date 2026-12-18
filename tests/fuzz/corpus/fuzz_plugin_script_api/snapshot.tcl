hefesto::plugin::register_command go {} {
    set s [hefesto::plugin::snapshot_open]
    set c [hefesto::plugin::snapshot_cell_find $s top]
    list [hefesto::plugin::snapshot_cell_info $s $c] [hefesto::plugin::snapshot_paint $s $c m1 {0 0 5 5}] \
        [hefesto::plugin::snapshot_children $s $c] [hefesto::plugin::snapshot_labels $s $c] \
        [hefesto::plugin::snapshot_properties $s $c] [hefesto::plugin::snapshot_selection $s] \
        [hefesto::plugin::snapshot_tech $s] [hefesto::plugin::release $s]
}
