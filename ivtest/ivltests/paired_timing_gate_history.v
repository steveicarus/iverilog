`timescale 1ps/1ps
module gate_pair(input A,B,stamp,en,output reg sh,rr);
  initial begin sh=0;rr=0;end
  specify
    $setuphold(posedge A,posedge B,10,10,sh,stamp,en);
    $recrem(posedge A,posedge B,10,10,rr,stamp,en);
  endspecify
endmodule
module top;
  reg a,b,stamp,en; wire sh,rr;
  gate_pair u(a,b,stamp,en,sh,rr);
  integer calls;
  reg failed;
  always @(sh or rr) if ($time>0) begin
    if ($time!=105 && $time!=205) begin
      $display("FAILED: notifier at %0t", $time); failed=1;
    end
    calls=calls+1;
  end
  initial begin a=0;b=0;stamp=1;en=0;calls=0;failed=0;
    #100 a=1; #2 stamp=0;en=1; #3 b=1; #1;
    if ({sh,rr} !== 2'b11) begin
      $display("FAILED: reference-first notifiers %b%b", sh,rr); failed=1;
    end
    a=0;b=0;stamp=1;en=0;
    #94 b=1; #2 stamp=0;en=1; #3 a=1; #1;
    if ({sh,rr} !== 0) begin
      $display("FAILED: data-first notifiers %b%b", sh,rr); failed=1;
    end
    a=0;b=0;stamp=1'bx;en=0;
    #94 a=1; #2 stamp=1;en=1; #3 b=1; #1;
    if ({sh,rr} !== 0 || !calls) begin
      $display("FAILED: disabled stamp: notifiers %b%b observations %0d", sh,rr,calls); failed=1;
    end
    if (!failed) $display("PASSED");
    $finish(0);
  end
endmodule
