module res #(parameter W = 2, parameter L = 1.5) (input a, b);
 localparam K = W * 2;
 wire [K-1:0] bus;
endmodule
module top;
 res #(.W(4)) r1 (x, y);
 res #(8, 3e-6) r2 (x, y);
endmodule
