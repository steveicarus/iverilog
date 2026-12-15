// Associative arrays that are class properties are only supported when the
// property is static. Check that the other uses give a sorry.

class reg_map;
  int regs[string];
  static int shared[string];

  function void add(string n, int v);
    regs[n] = v;
    shared[n] = v;
  endfunction
endclass

module test;
  reg_map m;
  int n;
  initial begin
    m = new;
    n = m.regs["ctrl"];
    n = m.regs.num();
    m.regs.delete("ctrl");
  end
endmodule
