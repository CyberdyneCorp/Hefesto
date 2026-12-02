// Gate-level user_project_wrapper of TAPEOUT-SHUTTLE-09 (hand-written fixture).
module user_project_wrapper (
    inout vccd1,
    inout vssd1,
    input wb_clk_i,
    input wb_rst_i,
    output [2:0] user_irq
);
  hefesto_macro mprj (
    .vccd1(vccd1),
    .vssd1(vssd1),
    .clk(wb_clk_i),
    .rst(wb_rst_i)
  );
endmodule
