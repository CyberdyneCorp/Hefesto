primitive udp(o, i); output o; input i; table 0:1; endtable endprimitive
module top(input clk, d, output q);
 reg r;
 always @(posedge clk) begin if (d) r <= 1; else begin r <= 0; end end
 initial r = 0;
 specify (d => q) = 1; endspecify
 function f; input x; f = x; endfunction
 assign q = d;
 casez (d) 1: ; endcase
endmodule
