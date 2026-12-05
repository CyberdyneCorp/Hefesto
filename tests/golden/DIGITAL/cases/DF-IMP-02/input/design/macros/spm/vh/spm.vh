// black-box module of the hand-made spm block (DF fixture)
(* blackbox *)
module spm(VPWR, VGND, a, b, y);
  inout VPWR;
  inout VGND;
  input a;
  input b;
  output y;
endmodule
