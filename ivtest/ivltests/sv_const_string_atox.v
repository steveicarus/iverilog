module top;
  parameter string str_nav = "Not a value";
  parameter string str_isp = "1_024";
  parameter string str_imx = "4_294_967_295";
  parameter string str_iov = "4_294_967_297";
  parameter integer inav = str_nav.atoi();
  parameter integer isp  = str_isp.atoi();
  parameter integer imx  = str_imx.atoi();
  parameter integer iov  = str_iov.atoi();
  parameter string str_hsp = "400";
  parameter string str_hmx = "FFFF_FFFF";
  parameter string str_hov = "1_0000_0001";
  parameter integer hnav = str_nav.atohex();
  parameter integer hsp  = str_hsp.atohex();
  parameter integer hmx  = str_hmx.atohex();
  parameter integer hov  = str_hov.atohex();
  parameter string str_osp = "2_000";
  parameter string str_omx = "37_777_777_777";
  parameter string str_oov = "40_000_000_001";
  parameter string str_oinv = "8";
  parameter string str_opre = "128";
  parameter string str_ound = "7_8";
  parameter string str_olead = "_8";
  parameter integer onav = str_nav.atooct();
  parameter integer osp  = str_osp.atooct();
  parameter integer omx  = str_omx.atooct();
  parameter integer oov  = str_oov.atooct();
  parameter integer oinv = str_oinv.atooct();
  parameter integer opre = str_opre.atooct();
  parameter integer ound = str_ound.atooct();
  parameter integer olead = str_olead.atooct();
  parameter string str_bsp = "100_0000_0000";
  parameter string str_bmx = "11111111_11111111_11111111_11111111";
  parameter string str_bov = "1_00000000_00000000_00000000_00000001";
  parameter integer bnav = str_nav.atobin();
  parameter integer bsp  = str_bsp.atobin();
  parameter integer bmx  = str_bmx.atobin();
  parameter integer bov  = str_bov.atobin();
  parameter string str_rfra = "1_234.5";
  parameter string str_rdup = "1__2.5_0";
  parameter string str_rexp = "1_0e2";
  parameter string str_rpre = "1_2.5x";
  parameter string str_rneg = "-1_234.5";
  parameter string str_rlead = "_1234";
  parameter real rfra = str_rfra.atoreal();
  parameter real rdup = str_rdup.atoreal();
  parameter real rexp = str_rexp.atoreal();
  parameter real rpre = str_rpre.atoreal();
  parameter real rneg = str_rneg.atoreal();
  parameter real rlead = str_rlead.atoreal();
  reg passed;

  initial begin
    passed = 1'b1;

    // Check atoi.
    if (inav !== 0) begin
      $display("FAILED: Expected 0 (dec), got %0d", inav);
      passed = 1'b0;
    end

    if (isp !== 1024) begin
      $display("FAILED: Expected 1024 (dec), got %0d", isp);
      passed = 1'b0;
    end

    if (imx !== -1) begin
      $display("FAILED: Expected -1 (dec), got %0d", imx);
      passed = 1'b0;
    end

    if (iov !== 1) begin
      $display("FAILED: Expected 1 on overflow (dec), got %0d", iov);
      passed = 1'b0;
    end

    // Check atohex.
    if (hnav !== 0) begin
      $display("FAILED: Expected 0 (hex), got %0d", hnav);
      passed = 1'b0;
    end

    if (hsp !== 1024) begin
      $display("FAILED: Expected 1024 (hex), got %0d", hsp);
      passed = 1'b0;
    end

    if (hmx !== -1) begin
      $display("FAILED: Expected -1 (hex), got %0d", hmx);
      passed = 1'b0;
    end

    if (hov !== 1) begin
      $display("FAILED: Expected 1 on overflow (hex), got %0d", hov);
      passed = 1'b0;
    end

    // Check atooct.
    if (onav !== 0) begin
      $display("FAILED: Expected 0 (oct), got %0d", onav);
      passed = 1'b0;
    end

    if (osp !== 1024) begin
      $display("FAILED: Expected 1024 (oct), got %0d", osp);
      passed = 1'b0;
    end

    if (omx !== -1) begin
      $display("FAILED: Expected -1 (oct), got %0d", omx);
      passed = 1'b0;
    end

    if (oov !== 1) begin
      $display("FAILED: Expected 1 on overflow (oct), got %0d", oov);
      passed = 1'b0;
    end

    if (oinv !== 0) begin
      $display("FAILED: Expected 0 on invalid digit (oct), got %0d", oinv);
      passed = 1'b0;
    end

    if (opre !== 10) begin
      $display("FAILED: Expected 10 on invalid digit (oct), got %0d", opre);
      passed = 1'b0;
    end

    if (ound !== 7) begin
      $display("FAILED: Expected 7 on invalid digit (oct), got %0d", ound);
      passed = 1'b0;
    end

    if (olead !== 0) begin
      $display("FAILED: Expected 0 after underscore (oct), got %0d", olead);
      passed = 1'b0;
    end

    // Check atobin.
    if (bnav !== 0) begin
      $display("FAILED: Expected 0 (bin), got %0d", bnav);
      passed = 1'b0;
    end

    if (bsp !== 1024) begin
      $display("FAILED: Expected 1024 (bin), got %0d", bsp);
      passed = 1'b0;
    end

    if (bmx !== -1) begin
      $display("FAILED: Expected -1 (bin), got %0d", bmx);
      passed = 1'b0;
    end

    if (bov !== 1) begin
      $display("FAILED: Expected 1 on overflow (bin), got %0d", bov);
      passed = 1'b0;
    end

    // Check atoreal.
    if (rfra != 1234.5) begin
      $display("FAILED: Expected 1234.5 (real), got %0f", rfra);
      passed = 1'b0;
    end

    if (rdup != 12.5) begin
      $display("FAILED: Expected 12.5 (real), got %0f", rdup);
      passed = 1'b0;
    end

    if (rexp != 1000.0) begin
      $display("FAILED: Expected 1000 (real), got %0f", rexp);
      passed = 1'b0;
    end

    if (rpre != 12.5) begin
      $display("FAILED: Expected 12.5 after stop (real), got %0f", rpre);
      passed = 1'b0;
    end

    if (rneg != -1234.5) begin
      $display("FAILED: Expected -1234.5 (real), got %0f", rneg);
      passed = 1'b0;
    end

    if (rlead != 0.0) begin
      $display("FAILED: Expected 0 before underscore (real), got %0f", rlead);
      passed = 1'b0;
    end

    if (passed) $display("PASSED");
  end
endmodule
