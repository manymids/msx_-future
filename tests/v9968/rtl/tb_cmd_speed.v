// Measures the speed of HRA!'s vdp_command.v (V9968 command engine) for the
// emulator's timing model.
//
// vdp_command.v and vdp_command_cache.v are used unmodified, wired as in
// vdp.v. The memory side follows vdp_vram_interface.v: a 16 clock cycle
// (h_count) with two access timings, A (h_count = 1, shared with the
// display and sprite fetches) and B (h_count = 9, shared with the CPU);
// the read data of an access arrives at the next access timing.
//   +slots=2  both timings free (blanking)
//   +slots=1  only timing B free (active display, the display uses A)
//
// Plusargs: +cmd=<R#46 value hex> +nx=<n> +ny=<n> +hs=<0|1> +slots=<1|2>
//           +mode=<g4|g5|g6|g7>
//           +feed=1  CPU transfer commands (LMMC, HMMC, LFMC): R#44 is
//                    written 'feedgap' clocks after TR goes to 1 (default 1)
// Prints: "CLOCKS <n>" from the R#46 write to CE = 0 (85.9MHz clocks).
// With +feed=1 also "BYTE <i> <n>": clocks from the i-th R#44 write to TR = 1
// (i = 0: from the R#46 write).
`timescale 1ns/1ps
module tb_cmd_speed;
	reg clk = 0, rst = 1;
	always #5.82 clk = ~clk;

	reg        wr = 0;
	reg  [5:0] num = 0;
	reg  [7:0] data = 0;
	wire       ce, tr;

	wire [17:0] ca;
	wire        cv, cr, cw, crde, cfs, cfe;
	wire [7:0]  cwd, crd;
	wire [17:0] a;
	wire        v, w;
	wire [31:0] wd;
	wire [3:0]  wm;
	reg  [31:0] rd = 0;
	reg         rde = 0;

	integer hs, slots;
	wire ready;
	reg [9:0] screen_mode;
	reg hs_r;

	vdp_command u_cmd (
		.reset_n(~rst), .clk(clk),
		.cache_vram_address(ca), .cache_vram_valid(cv), .cache_vram_ready(cr),
		.cache_vram_write(cw), .cache_vram_wdata(cwd), .cache_vram_rdata(crd),
		.cache_vram_rdata_en(crde), .cache_flush_start(cfs), .cache_flush_end(cfe),
		.register_write(wr), .register_num(num), .register_data(data),
		.clear_border_detect(1'b0), .read_color(1'b0),
		.status_command_execute(ce), .status_border_detect(), .status_transfer_ready(tr),
		.status_color(), .status_border_position(),
		.screen_mode(screen_mode), .vram_interleave(1'b0), .reg_text_back_color(8'd0),
		.reg_command_enable(1'b1), .reg_command_high_speed_mode(hs_r),
		.reg_ext_command_mode(1'b1), .reg_vram256k_mode(1'b1),
		.vram_access_mask(), .intr_command_end()
	);

	vdp_command_cache u_cache (
		.reset_n(~rst), .clk(clk), .start(1'b0),
		.cache_vram_address(ca), .cache_vram_valid(cv), .cache_vram_ready(cr),
		.cache_vram_write(cw), .cache_vram_wdata(cwd), .cache_vram_rdata(crd),
		.cache_vram_rdata_en(crde), .cache_flush_start(cfs), .cache_flush_end(cfe),
		.cpu_vram_address(18'd0), .cpu_vram_valid(1'b0), .cpu_vram_ready(),
		.cpu_vram_write(1'b0), .cpu_vram_wdata(8'd0), .cpu_vram_rdata(), .cpu_vram_rdata_en(),
		.command_vram_address(a), .command_vram_valid(v), .command_vram_ready(ready),
		.command_vram_write(w), .command_vram_wdata(wd), .command_vram_wdata_mask(wm),
		.command_vram_rdata(rd), .command_vram_rdata_en(rde)
	);

	// access timings of vdp_vram_interface.v
	reg [3:0] h_count = 0;
	always @(posedge clk) h_count <= h_count + 4'd1;
	wire timing_a = (h_count == 4'd1);
	wire timing_b = (h_count == 4'd9);
	assign ready = timing_b | (timing_a & (slots == 2));

	reg [31:0] mem [0:65535];
	reg        pending = 0;
	reg [31:0] pend_data;
	always @(posedge clk) begin
		rde <= 1'b0;
		// the read data of the previous access is delivered at the next
		// access timing (ff_vram_rdata_sel_d1 in vdp_vram_interface.v)
		if ((timing_a || timing_b) && pending) begin
			rd <= pend_data; rde <= 1'b1; pending <= 1'b0;
		end
		if (v && ready) begin
			if (w) begin
				if (!wm[0]) mem[a[17:2]][ 7: 0] <= wd[ 7: 0];
				if (!wm[1]) mem[a[17:2]][15: 8] <= wd[15: 8];
				if (!wm[2]) mem[a[17:2]][23:16] <= wd[23:16];
				if (!wm[3]) mem[a[17:2]][31:24] <= wd[31:24];
			end else begin
				pend_data <= mem[a[17:2]]; pending <= 1'b1;
			end
		end
	end

	task reg_wr(input [5:0] n, input [7:0] d);
		begin
			@(negedge clk); wr = 1; num = n; data = d;
			@(negedge clk); wr = 0;
		end
	endtask

	integer i, nx, ny, cmd, feed, feedgap, nbytes, tw;
	real t0, t1;
	reg [8*8-1:0] mode;
	initial begin
		if (!$value$plusargs("cmd=%h", cmd)) cmd = 8'h80;
		if (!$value$plusargs("nx=%d", nx)) nx = 16;
		if (!$value$plusargs("ny=%d", ny)) ny = 1;
		if (!$value$plusargs("hs=%d", hs)) hs = 0;
		if (!$value$plusargs("slots=%d", slots)) slots = 2;
		if (!$value$plusargs("mode=%s", mode)) mode = "g4";
		hs_r = hs[0];
		// screen_mode one-hot of vdp_timing_control_screen_mode.v
		case (mode)
			"g5": screen_mode = 10'b0000010000;
			"g6": screen_mode = 10'b0000100000;
			"g7": screen_mode = 10'b0001000000;
			default: screen_mode = 10'b0000001000;
		endcase
		for (i = 0; i < 65536; i = i + 1) mem[i] = 32'h11111111;
		repeat (6) @(negedge clk); rst = 0; repeat (6) @(negedge clk);
		// SX, SY, DX, DY, NX, NY, CLR, ARG
		reg_wr(32, 0); reg_wr(33, 0); reg_wr(34, 0); reg_wr(35, 2);
		reg_wr(36, 0); reg_wr(37, 0); reg_wr(38, 0); reg_wr(39, 0);
		reg_wr(40, nx[7:0]); reg_wr(41, nx[10:8]);
		reg_wr(42, ny[7:0]); reg_wr(43, ny[10:8]);
		reg_wr(44, 8'h05); reg_wr(45, 0);
		// LRMM: unit vector, whole window
		reg_wr(47, 0); reg_wr(48, 1); reg_wr(49, 0); reg_wr(50, 0);
		if (!$value$plusargs("feed=%d", feed)) feed = 0;
		if (!$value$plusargs("feedgap=%d", feedgap)) feedgap = 1;
		@(negedge clk); wr = 1; num = 46; data = cmd[7:0]; t0 = $realtime;
		@(negedge clk); wr = 0;
		@(negedge clk);
		if (feed) begin
			nbytes = 0;
			tw = 1;
			while (ce) begin
				if (tr) begin
					$display("BYTE %0d %0d", nbytes, tw);
					repeat (feedgap - 1) @(negedge clk);
					@(negedge clk); wr = 1; num = 44; data = nbytes[7:0] ^ 8'h5A;
					@(negedge clk); wr = 0;
					nbytes = nbytes + 1;
					tw = 1;
				end else begin
					@(negedge clk);
					tw = tw + 1;
				end
			end
		end
		while (ce) @(negedge clk);
		t1 = $realtime;
		$display("CLOCKS %0d", $rtoi((t1 - t0) / 11.64 + 0.5));
		repeat (2) @(negedge clk);
		$finish;
	end
endmodule
