#!/bin/sh
# TAPEOUT-FILL-DEN-03 reference: open_pdks check_density.py @ c6df28c1 (pins.toml [pdk_scripts.open_pdks])
# on input/chip.gds; its stdout is the report text of Q-TAPEOUT-50 (<top>.check_density.log).
set -u
cd input
python3 /opt/ref/share/pdk_scripts/open_pdks/sky130/custom/scripts/check_density.py chip.gds > ../chip.check_density.log
exit $?
