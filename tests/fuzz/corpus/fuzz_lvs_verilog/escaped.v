module top (Vdd, \a[1] );
 input Vdd;
 input \a[1] ;
 leaf u (.a(Vdd), .b(\a[1] ));
 fill f (Vdd);
 short s (Vdd, Vdd);
 .* ;
endmodule
