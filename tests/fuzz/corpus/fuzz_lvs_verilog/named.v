module inv(input A, output Y);
endmodule
module top(n1, n2);
  input n1; output n2;
  inv u1 (.Y(n2), .A(n1));
endmodule
