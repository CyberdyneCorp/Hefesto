// Gate-level user_project_wrapper of TAPEOUT-SHUTTLE-10 (hand-written fixture).
module user_project_wrapper (
    input wb_clk_i,
    input wb_rst_i,
    output [2:0] user_irq
);
  hefesto_macro mprj (
    .clk(wb_clk_i),
    .rst(wb_rst_i)
  );
endmodule
