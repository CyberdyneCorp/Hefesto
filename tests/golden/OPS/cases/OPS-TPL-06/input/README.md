# demo

Hefesto project on ihp-sg13g2 (PDK version 5e6d592e4002946a4616f798c357f0f3c06cf3b6), made from the built-in `analog-block` template.

- `demo.sch` and `demo.sym`: the top schematic and its symbol, with the pins IN, OUT, VDD and VSS.
- `demo.mag`: the top layout cell, with one metal1 port per pin.
- `tb_demo.sch`: a testbench of the block with the `mos_tt` corner of the PDK's `cornerMOSlv.lib` and an `.op`/`.tran` control block.
