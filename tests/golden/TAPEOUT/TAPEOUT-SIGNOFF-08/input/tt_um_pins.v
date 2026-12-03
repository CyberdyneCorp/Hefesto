// Hefesto-authored Tiny Tapeout top for TAPEOUT-SIGNOFF-08
module tt_um_pins (
    input  wire VGND,
    input  wire VDPWR,
    input  wire clk,
    input  wire ena,
    input  wire [7:0] ui_in,
    output wire [7:0] uo_out
);
  assign uo_out = ui_in;
endmodule
