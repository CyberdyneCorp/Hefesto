hefesto::plugin::register_command go {{name string -default ada}} {
    return "hi $name"
}
