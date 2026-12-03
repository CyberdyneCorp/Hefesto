# NG-CMD-01: extract sky130_fd_sc_hd__inv_1 for LVS (Magic, in /work).
load /work/input/sky130_fd_sc_hd__inv_1.mag
extract do local
extract all
ext2spice lvs
ext2spice -o inv_ext.spice
quit -noprompt
