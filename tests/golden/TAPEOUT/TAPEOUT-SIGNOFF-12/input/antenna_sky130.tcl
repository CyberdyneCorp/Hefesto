# TAPEOUT-SIGNOFF-12: Magic antennacheck on ant_sky130
gds read input/ant_sky130.gds
load ant_sky130
select top cell
extract do local
extract all
feedback clear
antennacheck
feedback save ant_sky130.feedback.tcl
puts stdout "signoff-ref antenna ant_sky130 [feedback count]"
quit -noprompt
