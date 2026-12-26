// Regression test for GitHub issue #1859
// The system tasks and functions that write to an argument must be able to
// write to a class property.

class Base;
  string s;
  int i;
  integer j;
  real r;
  bit [7:0] b;
  logic [79:0] w;

  function void format();
    $sformat(s, "a%0d", 1);
  endfunction

  function int scan(string line);
    return $sscanf(line, "%s %d %f %h", this.s, i, r, b);
  endfunction
endclass

class Derived extends Base;
  function void append(string t);
    $swrite(s, "%s", s, "%s", t);
  endfunction
endclass

module test;
  Base obj;
  Derived obj2;
  bit failed = 1'b0;
  int fd, count, seed, r1, r2;

  task automatic check_str(string what, string got, string want);
    if (got != want) begin
      $display("FAILED: %s: got '%s', expected '%s'", what, got, want);
      failed = 1'b1;
    end
  endtask

  task automatic check_int(string what, int got, int want);
    if (got !== want) begin
      $display("FAILED: %s: got %0d, expected %0d", what, got, want);
      failed = 1'b1;
    end
  endtask

  initial begin
    obj = new;
    obj2 = new;

    // In a method, and for an inherited property.
    obj.format();
    check_str("$sformat in a method", obj.s, "a1");
    obj2.format();
    obj2.append("b");
    check_str("$swrite in a method", obj2.s, "a1b");
    check_str("other object", obj.s, "a1");

    // Through an object handle.
    $sformat(obj.s, "%0d-%s", 25, "x");
    check_str("$sformat", obj.s, "25-x");
    $swrite(obj.s, "y", "%0d", 7);
    check_str("$swrite", obj.s, "y7");
    $swriteh(obj.s, 8'h3c);
    check_str("$swriteh", obj.s, "3c");
    $sformat(obj.w, "%s", "vector");
    if (obj.w !== "vector") begin
      $display("FAILED: $sformat to a vector: got %h", obj.w);
      failed = 1'b1;
    end

    // The property is also an input.
    obj.s = "%0d";
    $sformat(obj.s, obj.s, 4);
    $sformat(obj.s, "%s%s", obj.s, obj.s);
    check_str("$sformat from the property", obj.s, "44");

    // Properties of all types.
    check_int("$sscanf", obj.scan("abc -12 1.5 7f"), 4);
    check_str("$sscanf %s", obj.s, "abc");
    check_int("$sscanf %d", obj.i, -12);
    if (obj.r != 1.5) begin
      $display("FAILED: $sscanf %%f: got %f", obj.r);
      failed = 1'b1;
    end
    check_int("$sscanf %h", obj.b, 8'h7f);

    // Files.
    fd = $fopen("work/br_gh1859.txt", "w");
    $fdisplay(fd, "hello");
    $fdisplay(fd, "one 23");
    $fclose(fd);
    fd = $fopen("work/br_gh1859.txt", "r");
    check_int("$fgets", $fgets(obj.s, fd), 6);
    check_str("$fgets", obj.s, "hello\n");
    check_int("$fscanf", $fscanf(fd, "%s %d", obj.s, obj.j), 2);
    check_str("$fscanf %s", obj.s, "one");
    check_int("$fscanf %d", obj.j, 23);
    $fclose(fd);

    // The value of the seed is read and written.
    seed = 5;
    obj.i = 5;
    repeat (3) begin
      r1 = $random(seed);
      r2 = $random(obj.i);
      check_int("$random", r2, r1);
      check_int("$random seed", obj.i, seed);
    end

    // Two threads with an automatic variable for the object.
    fork
      begin
        automatic Base a = new;
        #1 $sformat(a.s, "first");
        #2 check_str("first thread", a.s, "first");
      end
      begin
        automatic Base a = new;
        #2 $sformat(a.s, "second");
        #2 check_str("second thread", a.s, "second");
      end
    join

    if (!failed) $display("PASSED");
  end
endmodule
