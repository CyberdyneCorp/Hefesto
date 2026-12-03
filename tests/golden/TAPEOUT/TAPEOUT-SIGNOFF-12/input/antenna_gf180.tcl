# TAPEOUT-SIGNOFF-12: Magic antennacheck on ant_gf180
gds read input/ant_gf180.gds
load ant_gf180
select top cell
extract do local
extract all
feedback clear
antennacheck
feedback save ant_gf180.feedback.tcl
puts stdout "signoff-ref antenna ant_gf180 [feedback count]"
quit -noprompt
