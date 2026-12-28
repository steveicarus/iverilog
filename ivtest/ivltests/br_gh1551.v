// Check that using a property of a null object is reported as an error, and
// that it does not abort vvp. Each error stops only its own process before the
// simulation finishes, so every process below reports one error.

module test;

  class D;
    int v;
  endclass

  class C;
    int v;
    logic [15:0] w;
    real r;
    string s;
    D d;
    int da[];
    int q[$];
    real qr[$];
    string qs[$];

    function void set(int x);
      v = x;
    endfunction

    function int get();
      return v;
    endfunction
  endclass

  C c;
  D d;
  int i;
  real r;
  string s;
  int q[$];

  // Writes
  initial begin : write_vec
    c.v = 1;
    $display("FAILED: write_vec continued");
  end
  initial begin : write_part  c.w[7:4] = 1; end
  initial begin : write_real  c.r = 1.0; end
  initial begin : write_str   c.s = "a"; end
  initial begin : write_obj   c.d = d; end
  initial begin : write_dar   c.da[0] = 1; end
  initial begin : write_queue c.q[0] = 1; end
  initial begin : method_set  c.set(1); end

  // Reads
  initial begin : read_vec
    i = c.v;
    $display("FAILED: read_vec continued");
  end
  initial begin : read_real   r = c.r; end
  initial begin : read_str    s = c.s; end
  initial begin : read_obj    d = c.d; end
  initial begin : read_dar    i = c.da[0]; end
  initial begin : read_size   i = c.q.size(); end
  initial begin : test_null   if (c.d == null) i = 1; end
  initial begin : method_get  i = c.get(); end

  // Queue methods
  initial begin : push_back   c.q.push_back(1); end
  initial begin : push_front  c.qr.push_front(1.0); end
  initial begin : insert      c.qs.insert(0, "a"); end
  initial begin : pop_front   i = c.q.pop_front(); end
  initial begin : pop_back    s = c.qs.pop_back(); end
  initial begin : delete_all  c.q.delete(); end
  initial begin : delete_one  c.q.delete(0); end
  initial begin : sort        c.q.sort(); end
  initial begin : rsort       c.q.rsort(); end
  initial begin : reverse     c.q.reverse(); end
  initial begin : shuffle     c.q.shuffle(); end
  initial begin : min         q = c.q.min(); end
  initial begin : max         q = c.q.max(); end
  initial begin : unique_val  q = c.q.unique(); end
  initial begin : unique_idx  q = c.q.unique_index(); end
  initial begin : find_all    q = c.q.find with (item == 1); end
  initial begin : find_idx    q = c.q.find_index with (item == 1); end
  initial begin : find_first  q = c.q.find_first with (item == 1); end
  initial begin : find_first_idx q = c.q.find_first_index with (item == 1); end
  initial begin : find_last   q = c.q.find_last with (item == 1); end
  initial begin : find_last_idx  q = c.q.find_last_index with (item == 1); end

  initial #1 $display("FAILED: the simulation continued");

endmodule
