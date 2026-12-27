# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Desktop Beta flow, broken schematic variant (m9-lvs-simulation task 20.2, the schematic half of the
# broken-variant cross-probe): beta_inv.sch (beta_inv_sch.tcl) with the pfet drain on a net of its own,
# Y_CUT, so Y reaches only the nfet drain. It is the schematic counterpart of <pdk>/beta_inv_broken.tcl,
# which cuts the layout instead. run_beta.py --step lvs-broken-sch draws it into <work>/broken/beta_inv.sch
# and expects `lvs -layout beta_inv broken/beta_inv.sch` (the clean layout) to report the mismatch on Y.
#
# run_beta.py prepends PDK_VARIANT, the PIN array, ../beta_schem_common.tcl and <pdk>/beta_sch.tcl.

set ::PORTS {A ipin Y opin VDD iopin VSS iopin}
schematic pdk $PDK_VARIANT
schematic new schematic beta_inv.sch
device $NMOS_SYM 0 200 $NMOS_PROPS [fet_pins $NMOS_PINS {d Y g A s VSS b VSS}]
device $PMOS_SYM 0 -200 $PMOS_PROPS [fet_pins $PMOS_PINS {d Y_CUT g A s VDD b VDD}]
schematic save
schematic netlist beta_inv.spice -topsubckt
puts "BETA netlist [file normalize beta_inv.spice]"
quit -noprompt
