// Check the indices of a virtual interface property in a class: an array
// needs one index per dimension, and a single handle has none.
interface bus_if;
  logic [7:0] data;
endinterface

class env;
  virtual bus_if va[2];
  virtual bus_if v;
  task run();
    va.data = 1;
    v[0].data = 2;
    $display("%h", va[0][1].data);
  endtask
endclass

module test;
  bus_if b0();
  initial $display("FAILED");
endmodule
