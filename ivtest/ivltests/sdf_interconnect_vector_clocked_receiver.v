`timescale 1ps/1ps
module clocked_source(input CLK, input read_en, input [7:0] D, output [7:0] Q);
   reg [7:0] stored;
   always @(posedge CLK) if (read_en) stored <= D;
   assign Q = stored;
   specify
      if (read_en) (posedge CLK => (Q[0] : 1'bx)) = (2,3);
      if (read_en) (posedge CLK => (Q[5] : 1'bx)) = (4,6);
   endspecify
endmodule

module receiver(input [7:0] I, input sample_clk, output reg [7:0] saved);
   always @(posedge sample_clk) saved <= I;
endmodule

module test;
   reg clk, sample_clk, read_en;
   reg [7:0] data;
   wire [7:0] bus, left_word, peer_word;
   integer errors;
   clocked_source src(clk, read_en, data, bus);
   receiver left(bus, sample_clk, left_word), peer(bus, sample_clk, peer_word);

   task capture_after;
      input integer wait_ps;
      input [7:0] expected_left, expected_peer;
      begin
         #(wait_ps) sample_clk = 1;
         #1 sample_clk = 0;
         if (left_word !== expected_left || peer_word !== expected_peer) begin
            $display("At %0d ps left/peer sampled %02h/%02h, expected %02h/%02h",
                     $time-1, left_word, peer_word, expected_left, expected_peer);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors=0; clk=0; sample_clk=0; read_en=1; data=0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_vector_clocked_receiver.sdf", test);
      #19 clk=1; #40 clk=0;
      data=8'h21; #40 clk=1;
      // Bit 5 arrives at +9 on both receivers. Bit 0 arrives at +13/+18.
      capture_after(10, 8'h20, 8'h20);
      capture_after(4,  8'h21, 8'h20);
      capture_after(4,  8'h21, 8'h21);
      #20 clk=0; data=0; #40 clk=1;
      // Bit 5 falls at +11 on both receivers. Bit 0 falls at +17/+24.
      capture_after(12, 8'h01, 8'h01);
      capture_after(7,  8'h00, 8'h01);
      capture_after(5,  8'h00, 8'h00);
      if (errors == 0) $display("PASSED");
      else $display("FAILED: %0d capture errors", errors);
   end
endmodule
