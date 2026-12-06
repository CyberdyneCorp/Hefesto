v {xschem version=3.4.8RC file_version=1.3}
G {}
K {}
V {}
S {}
F {}
E {}
T {Testbench of demo (ihp-sg13g2, PDK version 5e6d592e4002946a4616f798c357f0f3c06cf3b6)} 0 -420 0 0 0.4 0.4 {}
C {demo.sym} 300 0 0 0 {name=x1}
C {devices/lab_pin.sym} 220 0 0 0 {name=l1 lab=IN}
C {devices/lab_pin.sym} 380 0 0 0 {name=l2 lab=OUT}
C {devices/lab_pin.sym} 300 -60 0 0 {name=l3 lab=VDD}
C {devices/gnd.sym} 300 60 0 0 {name=l4 lab=0}
C {devices/vsource.sym} 0 -100 0 0 {name=VDD value=1.2}
C {devices/lab_pin.sym} 0 -130 0 0 {name=l5 lab=VDD}
C {devices/gnd.sym} 0 -70 0 0 {name=l6 lab=0}
C {devices/vsource.sym} 100 100 0 0 {name=VIN value="pulse(0 1.2 0 1n 1n 10n 20n)"}
C {devices/lab_pin.sym} 100 70 0 0 {name=l7 lab=IN}
C {devices/gnd.sym} 100 130 0 0 {name=l8 lab=0}
C {devices/code_shown.sym} 560 -340 0 0 {name=MODELS only_toplevel=false
value=".lib cornerMOSlv.lib mos_tt
"}
C {devices/code_shown.sym} 560 -200 0 0 {name=CONTROL only_toplevel=false
value=".control
save all
op
tran 0.1n 40n
write tb_demo.raw
.endc
"}
