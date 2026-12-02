# view3d/overlay test data

Hand-written inputs of `tests/unit/view3d/overlay/` (owner: OVERLAY, M10 round 7).

- `couple.ext`: the `.ext` of cell `couple` (three metal1 wires at y = 0, 4
  and 8, written by the tests as `couple.mag`) on the restest technology of
  golden case NL-RES-01. It follows capability `extract-file-format`
  "Record grammar": the header (`scale 1000 1 1`, four resistance classes),
  one `node` record per wire (R, C in aF with cscale 1, x, y, layer, four
  area/perimeter pairs) and two `cap` records (2.5 fF between `a` and `b`,
  0.5 fF between `b` and `c`).

The captured Magic outputs the tests also read are not copied here: they are
NL-RES-01's `expected/collected/input/wire.ext` and
`expected/collected/wire.res.ext`, and NL-SIM-05's `input/inv.res.ext`, read
from `tests/golden/NETLIST/cases/`.

- `wire_op.spice` and `wire_op.raw` (task 15.4): the deck that
  `sim_run_field_test.cpp` prepares for NL-RES-01's `wire` (port `in` added)
  as a mode-`rc` layout DUT (operating point, `in` at 0.9 V, level-1
  models), and the ASCII raw file ngspice-45.2 wrote for it
  (`SPICE_ASCIIRAWFILE=1 ngspice -b -r wire_op.raw wire_op.spice`). The test
  checks that the job loads exactly this deck; regenerate both when the deck
  preparation changes.
