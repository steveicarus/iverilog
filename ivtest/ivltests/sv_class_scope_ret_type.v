// Check class-scoped typedefs and related scoped types as function return types
// (in-class methods, extern prototypes, out-of-block definitions, and
// standalone functions).

package pkg;
  typedef logic [15:0] pkg_word_t;
endpackage

interface my_if;
  logic sig;
endinterface

class P #(int W = 8);
  typedef logic [W-1:0] vec_t;
endclass

class Outer;
  typedef int outer_t;
endclass

class C;
  typedef int word_t;
  typedef logic [7:0] byte_t;
  extern function word_t f();
  extern function C::word_t f2();
  extern function C::byte_t [1:0] f_packed();
  extern function pkg::pkg_word_t f_pkg();
  extern function P#(12)::vec_t f_param();
  extern function Outer::outer_t f_other();
  extern function virtual my_if f_vif(virtual my_if v);
  extern function imp_ret();

  function C::word_t inside_f();
    return 11;
  endfunction

  function P#(12)::vec_t inside_param();
    return 12'habc;
  endfunction
endclass

function C::word_t C::f();
  return 4;
endfunction

function C::word_t C::f2();
  return 7;
endfunction

function C::byte_t [1:0] C::f_packed();
  return 16'h1234;
endfunction

function pkg::pkg_word_t C::f_pkg();
  return 16'h5678;
endfunction

function P#(12)::vec_t C::f_param();
  return 12'hdef;
endfunction

function Outer::outer_t C::f_other();
  return 99;
endfunction

function virtual my_if C::f_vif(virtual my_if v);
  return v;
endfunction

function C::imp_ret();
  return 1'b1;
endfunction

module test;
  function C::word_t standalone(input C::word_t x);
    return x + 1;
  endfunction

  function P#(12)::vec_t standalone_param();
    return 12'h321;
  endfunction

  my_if u_if();
  C c;
  virtual my_if vif;
  int errors = 0;

  initial begin
    c = new;
    if (c.f() !== 4) begin
      $display("FAILED: f=%0d", c.f());
      errors += 1;
    end
    if (c.f2() !== 7) begin
      $display("FAILED: f2=%0d", c.f2());
      errors += 1;
    end
    if (c.f_packed() !== 16'h1234) begin
      $display("FAILED: f_packed=%h", c.f_packed());
      errors += 1;
    end
    if (c.f_pkg() !== 16'h5678) begin
      $display("FAILED: f_pkg=%h", c.f_pkg());
      errors += 1;
    end
    if (c.f_param() !== 12'hdef) begin
      $display("FAILED: f_param=%h", c.f_param());
      errors += 1;
    end
    if (c.f_other() !== 99) begin
      $display("FAILED: f_other=%0d", c.f_other());
      errors += 1;
    end
    vif = c.f_vif(u_if);
    if (vif == null) begin
      $display("FAILED: f_vif");
      errors += 1;
    end
    if (c.imp_ret() !== 1'b1) begin
      $display("FAILED: imp_ret=%b", c.imp_ret());
      errors += 1;
    end
    if (c.inside_f() !== 11) begin
      $display("FAILED: inside_f=%0d", c.inside_f());
      errors += 1;
    end
    if (c.inside_param() !== 12'habc) begin
      $display("FAILED: inside_param=%h", c.inside_param());
      errors += 1;
    end
    if (standalone(41) !== 42) begin
      $display("FAILED: standalone=%0d", standalone(41));
      errors += 1;
    end
    if (standalone_param() !== 12'h321) begin
      $display("FAILED: standalone_param=%h", standalone_param());
      errors += 1;
    end

    if (errors == 0)
      $display("PASSED");
  end
endmodule
