`timescale 1ns/1ps
`define W 3
`define PAIR(a, b) {a, b}
`ifdef MISSING
module gone; endmodule
`else
module top;
 wire [`W-1:0] v;
 leaf u (`PAIR(v[2], v[1]));
endmodule
`endif
`undef W
