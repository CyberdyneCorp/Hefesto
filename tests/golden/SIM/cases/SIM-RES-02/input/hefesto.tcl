# SIM-RES-02: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res02
catch {sim analysis add tran 0 10n} err; puts $err
catch {sim analysis add ac dec 0 1 1g} err; puts $err
catch {sim analysis add dc V9 0 1 0.1} err; puts $err
catch {sim analysis add noise v(out) V9 dec 10 1 1g} err; puts $err
catch {sim analysis add tf v(out) V9} err; puts $err
catch {sim analysis add tran 1p -1n} err; puts $err
