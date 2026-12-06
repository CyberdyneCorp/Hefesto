# demo

Hefesto project on gf180mcuD (PDK version 5740c4a81c42f9fe4af5ef2ee258a99151053d28), made from the built-in `analog-block` template.

- `demo.sch` and `demo.sym`: the top schematic and its symbol, with the pins IN, OUT, VDD and VSS.
- `demo.mag`: the top layout cell, with one metal1 port per pin.
- `tb_demo.sch`: a testbench of the block with the PDK's `design.ngspice` include and the `typical` section of `sm141064.ngspice` and an `.op`/`.tran` control block.
