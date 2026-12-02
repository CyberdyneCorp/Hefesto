# SIM-RES-01: the Hefesto side (tools/golden/authoring/sim_cases.py); writes the compared files under out/.
file mkdir out
sim testbench new res01_op
sim dut none input/op.cir
set job [lindex [sim run -wait] 0]
sim export $job out/op.raw -format raw
sim testbench new res01_dc
sim dut none input/dc.cir
set job [lindex [sim run -wait] 0]
sim export $job out/dc.raw -format raw
sim testbench new res01_ac
sim dut none input/ac.cir
set job [lindex [sim run -wait] 0]
sim export $job out/ac.raw -format raw
sim testbench new res01_tran
sim dut none input/tran.cir
set job [lindex [sim run -wait] 0]
sim export $job out/tran.raw -format raw
sim testbench new res01_noise
sim dut none input/noise.cir
set job [lindex [sim run -wait] 0]
sim export $job out/noise.raw -format raw
sim testbench new res01_tf
sim dut none input/tf.cir
set job [lindex [sim run -wait] 0]
sim export $job out/tf.raw -format raw
