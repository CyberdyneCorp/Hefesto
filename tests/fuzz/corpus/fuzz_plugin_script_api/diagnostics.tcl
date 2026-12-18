hefesto::plugin::emit_diagnostic info FZ-NOTE-001 hello -cell top -x 1 -y 2
catch {hefesto::plugin::emit_diagnostic shout FZ-NOTE-001 x}
catch {hefesto::plugin::emit_diagnostic error MAGIC-X-001 [string repeat y 70000]}
catch {hefesto::plugin::emit_diagnostic warning FZ-NOTE-001 x -x notanumber}
for {set i 0} {$i < 50} {incr i} { hefesto::plugin::emit_diagnostic info FZ-LOOP-001 $i }
catch {hefesto::plugin::post_command "box 0 0 1 1"}
catch {hefesto::plugin::register_panel p {}}
catch {hefesto::plugin::has_fn 7}
catch {hefesto::plugin::has_fn -1}
hefesto::plugin::host_version
