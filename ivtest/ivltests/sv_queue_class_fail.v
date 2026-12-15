// Check the errors and the unsupported cases for dynamic arrays and
// queues of class handles.

class base;
  int v;
  function int get();
    return v;
  endfunction
endclass

class other;
  int w;
endclass

class holder;
  base q[$];
  base d[];
endclass

module test;
  base q[$];
  base d[];
  other o;
  int i;

  initial begin
    i = q[0].v;
    q[0].v = 1;
    i = q[0].get();
    i = d[0].v;
    q[0] = o;
    q.push_back(o);
    q[0] = 5;
  end
endmodule
