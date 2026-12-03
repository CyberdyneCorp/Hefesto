# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Desktop Beta flow, broken LVS variant (m9-lvs-simulation task 20.2, M9 round 9): beta_inv_broken is
# beta_inv (beta_inv.tcl) with the metal1 strip that joins the two drains cut below the Y
# contact, so the nfet drain is a net of its own and Y reaches only the pfet drain. run_beta.py
# --step lvs-broken draws beta_inv.tcl as cell beta_inv_broken, runs this cut before `finish`, then
# expects `lvs -layout beta_inv_broken beta_inv.sch` to report the mismatch on Y.

box 1.88um 1.30um 2.20um 1.60um
erase metal1
