catch {hefesto::plugin::register_command Bad {} {}}
catch {hefesto::plugin::register_command ok {{a int} {a int}} {}}
catch {hefesto::plugin::register_command e {{k enum required -values {}}} {}}
catch {hefesto::plugin::register_command t {{k weird}} {}}
catch {hefesto::plugin::register_command args {{args string}} {}}
catch {hefesto::plugin::_register_command x y 0 5 a b c}
catch {hefesto::plugin::_register_command x y 0 1 a enum 0 0 {} {} 99999 v}
catch {hefesto::plugin::_register_command x y 0 -1}
catch {hefesto::plugin::_register_format importer fz.a A layout 3 .a}
catch {hefesto::plugin::_register_format sideways fz.a A layout 0}
catch {hefesto::plugin::register_importer fz.data {.fz} {return} -kind solid}
hefesto::plugin::register_importer fz.data {.fz} {
    set t [hefesto::plugin::istream_read $in 100]
    hefesto::plugin::istream_seek $in 0
    hefesto::plugin::istream_size $in
}
hefesto::plugin::register_exporter fz.data {.fz} {
    hefesto::plugin::ostream_write $out [hefesto::plugin::snapshot_paint $snapshot $cell m1]
}
hefesto::plugin::register_command go {{n int -default 3} {shape enum -values {a b} -default a}} {
    return [list $n $shape]
} -mutates 1
