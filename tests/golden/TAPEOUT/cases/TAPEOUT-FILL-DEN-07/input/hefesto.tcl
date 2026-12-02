# TAPEOUT-FILL-DEN-07, Hefesto side (provisional: COMMANDS, m13-tapeout-fill task 9.1, fixes the syntax).
# density check of the input; the report files go to the work directory (chip1000.json, chip1700.json).
cd [file join [file dirname [info script]]]
density check chip1000.gds chip1700.gds -o ..
quit -noprompt
