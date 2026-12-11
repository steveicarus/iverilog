// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later

`timescale 1ps/1ps
module read_source(input E, F);
  wire [3:5] word;
  assign word[4] = E;
  assign word[4] = F;
  assign word[5] = E;
  wire tap = word[4];
endmodule

module tb;
  reg e1, f1, e2, f2;
  read_source left(e1, f1);
  read_source right(e2, f2);

  wire left_bit = left.word[4];
  wire right_bit = right.word[4];
  wire left_alias = left.tap;
  wire right_alias = right.tap;
  wire [1:0] joined = {left.word[4], right.word[4]};
  wire [1:0] slice = left.word[4:5];
  integer errors;

  task check;
    input [1:0] bits, aliases, left_slice;
    begin
      if ({left_bit, right_bit} !== bits || joined !== bits) begin
        $display("FAILED at %0d: bits %b%b, concatenation %b, expected %b",
                 $time, left_bit, right_bit, joined, bits);
        errors = errors + 1;
      end
      if ({left_alias, right_alias} !== aliases) begin
        $display("FAILED at %0d: aliases %b%b, expected %b",
                 $time, left_alias, right_alias, aliases);
        errors = errors + 1;
      end
      if (slice !== left_slice) begin
        $display("FAILED at %0d: slice %b, expected %b", $time, slice, left_slice);
        errors = errors + 1;
      end
    end
  endtask

  initial begin
    errors = 0;
    e1=0; f1=0; e2=1; f2=1; #1 check(2'b01, 2'b01, 2'b00);
    f1=1; f2=0;             #1 check(2'bxx, 2'bxx, 2'bx0);
    f1=1'bz; f2=1'bz;        #1 check(2'b01, 2'b01, 2'b00);
    e1=1; e2=0;             #1 check(2'b10, 2'b10, 2'b11);
    force left.tap=0;       #1 check(2'b10, 2'b00, 2'b11);
    release left.tap;       #1 check(2'b10, 2'b10, 2'b11);
    if (errors == 0) $display("PASSED");
  end
endmodule
