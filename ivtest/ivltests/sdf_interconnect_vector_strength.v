`timescale 1ps/1ps
module driver(input [1:0] d, input boost, output [1:0] Q);
   assign (weak1, weak0) Q = d;
   assign Q = boost ? d : 2'bzz;
endmodule

module load(input [1:0] I); endmodule

module test;
   reg [1:0] d;
   reg boost, failed;
   wire [1:0] bus;
   driver src(d, boost, bus);
   load left(bus), peer(bus);

   task check;
      input [23:0] target, raw;
      reg [23:0] high, low, bypass;
      begin
         $sformat(high, "%v", left.I[1]);
         $sformat(low, "%v", left.I[0]);
         $sformat(bypass, "%v", peer.I[1]);
         if (high !== target || low !== raw || bypass !== raw) begin
            $display("Wrong drive at %0d ps: left[1]=%s left[0]=%s peer[1]=%s", $time, high, low, bypass);
            failed = 1;
         end
      end
   endtask

   initial begin
      failed = 0;
      d = 0; boost = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_vector_bit.sdf", test);
      #1 check("We0", "We0");
      #18 d = 3;
      #1 check("We0", "We1");
      // The stronger one is still due at 25 ps.
      #1 boost = 1;
      #1 check("We0", "St1");
      #3 check("St1", "St1");
      #1 boost = 0;
      #1 check("We1", "We1");
      #12 d = 0;
      #1 check("We1", "We0");
      #7 check("We0", "We0");
      if (!failed) $display("PASSED");
   end
endmodule
