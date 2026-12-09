# {name}

Hefesto project on {pdk} (PDK version {pdk_version}), made from the built-in `analog-block` template.

- `{name}.sch` and `{name}.sym`: the top schematic and its symbol, with the pins IN, OUT, VDD and VSS.
- `{name}.mag`: the top layout cell, with one metal1 port per pin.
- `tb_{name}.sch`: a testbench of the block with the `mos_tt` corner of the PDK's `cornerMOSlv.lib` and an `.op`/`.tran` control block.
