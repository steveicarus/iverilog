module test;
  typedef enum logic {BIT_ZERO = '0, BIT_ONE = '1} bit_t;
  typedef enum logic [3:0] {STATE_IDLE = '0, STATE_ERR = '1, STATE_OTHER = 4'd7} state_t;
  typedef enum logic signed [7:0] {SIGNED_ALL = '1} signed_t;
  typedef enum logic [64:0] {WIDE_ALL = '1} wide_t;
  logic [3:0] logic_ones = '1;

  initial begin
    if (BIT_ZERO !== 1'b0 || BIT_ONE !== 1'b1
        || STATE_IDLE !== 4'h0 || STATE_OTHER !== 4'd7 || logic_ones !== 4'hf)
      $fatal(1, "An existing control changed");
    if (STATE_ERR !== 4'hf || SIGNED_ALL !== 8'hff || WIDE_ALL !== {65{1'b1}})
      $fatal(1, "Enum fill did not reach its base width: narrow=%h signed=%h wide=%h",
             STATE_ERR, SIGNED_ALL, WIDE_ALL);
    $display("PASSED");
  end
endmodule
