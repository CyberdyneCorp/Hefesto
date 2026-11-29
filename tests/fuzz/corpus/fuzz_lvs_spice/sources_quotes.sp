* sources and quotes (R3-7 i, NG-REP-04)
.subckt top a b"q c d
V1 a b"q 1.8 vmod
I1 a c 0 imod
E1 a b"q c d 2 emod
R1 a b"q 1k
X1 a c undefined_dev w=1 l=0.15 w=2
.include nowhere.sp
.ends
