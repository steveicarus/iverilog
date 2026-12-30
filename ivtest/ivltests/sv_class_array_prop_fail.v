// Check the messages for calls and indices that are not supported for the
// properties of an element of an array of objects.

module test;
  class B;
    int q[$];
  endclass

  B ba[2];

  initial begin
    ba[0] = new;
    ba[0].q.push_back(4);
    $display("%0d", ba[0].q[$]);
    $display("FAILED");
  end
endmodule
