hefesto::plugin::register_command go {} {
    catch {hefesto::plugin::run_command "box 0 0 2 2; paint m1"}
    catch {hefesto::plugin::run_command ""}
    catch {hefesto::plugin::run_command "undo"}
    catch {hefesto::plugin::run_command "fz::go"}
    catch {hefesto::plugin::run_command "save /etc/passwd"}
    hefesto::plugin::run_command "box 0 0 3 3"
    hefesto::plugin::run_command "paint m1"
}
