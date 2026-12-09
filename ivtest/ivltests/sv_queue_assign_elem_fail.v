// Array locator results cannot be stored in a queue with a different
// element type, because the queue copy cannot convert element widths.

module test;

  byte bq[$];
  byte bq2[$];
  int iq[$];
  byte bd[];
  int id[];

  initial begin
    bq = '{-5, 3};
    iq = bq.min();
    iq = bq.unique();
    iq = bq.find() with (item > 0);
    bq2 = bq.unique_index();
    bd = new[1];
    id = bd.min();
  end

endmodule
