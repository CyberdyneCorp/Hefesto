# TAPEOUT-FILL-DEN-10, Hefesto side (provisional: COMMANDS, task 9.1, fixes the syntax).
# The built-in gf180mcu rule set as a hefesto.density/1 rule list.
cd [file join [file dirname [info script]]]
density rules gf180mcuD -json ../rules.json
quit -noprompt
