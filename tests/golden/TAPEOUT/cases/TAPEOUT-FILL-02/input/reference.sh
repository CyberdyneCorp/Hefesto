#!/bin/sh
# TAPEOUT-FILL-02 reference: open_pdks generate_fill.py @ c6df28c1 (pins.toml [pdk_scripts.open_pdks])
# on input/chip.gds, with PDK_ROOT and PDK from case.toml [env].
set -u
cd input
python3 /opt/ref/share/pdk_scripts/open_pdks/sky130/custom/scripts/generate_fill.py chip.gds
status=$?
python3 -c 'import gzip, shutil, sys; shutil.copyfileobj(gzip.open(sys.argv[1]), open(sys.argv[2], "wb"))' \
    chip_fill_pattern.gds.gz ../fill_pattern.gds || status=1
exit $status
