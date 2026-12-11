// Observe both directions of a port connection to a packed bit or part.
module pad(inout pin, input drive, output sense);
   assign pin = drive;
   assign sense = pin;
endmodule

module pair(inout [1:0] pin, input [1:0] drive, output [1:0] sense);
   assign pin = drive;
   assign sense = pin;
endmodule

module top;
   wire [6:3] down;
   wire [3:6] up;
   reg [3:0] down_drive, up_drive;
   reg left_drive, peer_drive;
   reg [1:0] pair_drive;
   wire left_sense, peer_sense;
   wire [1:0] pair_sense;
   integer errors;

   assign down = down_drive;
   assign up = up_drive;
   pad left(down[5], left_drive, left_sense);
   pad peer(down[5], peer_drive, peer_sense);
   pair lane(up[4:5], pair_drive, pair_sense);

   task check;
      input [3:0] want_down, want_up;
      input want_pin;
      input [1:0] want_pair;
      begin
         #1;
         if (down !== want_down || up !== want_up ||
             left_sense !== want_pin || peer_sense !== want_pin ||
             pair_sense !== want_pair) begin
            $display("At %0d: buses %b/%b (expected %b/%b), pads %b/%b (expected %b), pair %b (expected %b)",
                     $time, down, up, want_down, want_up, left_sense,
                     peer_sense, want_pin, pair_sense, want_pair);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors = 0;
      left_drive = 1'bz;
      peer_drive = 1'bz;
      pair_drive = 2'bzz;
      down_drive = 4'b1100;
      up_drive = 4'b0011;
      check(4'b1100, 4'b0011, 1'b1, 2'b01);

      // The neighbors change while both selected inputs keep their values.
      down_drive = 4'b0111;
      up_drive = 4'b1010;
      check(4'b0111, 4'b1010, 1'b1, 2'b01);

      // Release the parent drivers on the selected bits. Children drive back.
      down_drive = 4'b0z11;
      up_drive = 4'b1zz0;
      left_drive = 1'b0;
      pair_drive = 2'b10;
      check(4'b0011, 4'b1100, 1'b0, 2'b10);

      peer_drive = 1'b1;
      up_drive = 4'b1010;
      check(4'b0x11, 4'b1xx0, 1'bx, 2'bxx);

      left_drive = 1'bz;
      pair_drive = 2'bzz;
      check(4'b0111, 4'b1010, 1'b1, 2'b01);

      peer_drive = 1'bz;
      down_drive = 4'bzzzz;
      up_drive = 4'bzzzz;
      check(4'bzzzz, 4'bzzzz, 1'bz, 2'bzz);
      if (errors == 0) $display("PASSED");
      else $display("FAILED: %0d samples", errors);
   end
endmodule
