// A string method that is not supported in a constant function must give a
// message.
module test;
  function automatic string up(string s); return s.toupper(); endfunction
  localparam P = up("abc");
  initial $display("FAILED %s", P);
endmodule
