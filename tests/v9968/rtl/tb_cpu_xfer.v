// CPU transfer commands (LMMC, HMMC, LFMC) fed by a fast Z80 doing OTIR to
// port #9B (R#44 indirect) without polling TR, on HRA!'s V9968 RTL: the
// R#44 write is held with /WAIT until TR = 1 (color_write_hold). For the
// emulator's timing of these commands with v9968_wait on (t_wait.tcl).
//
// As tb_cpu_wait.v, with vdp_command.v added (wired as in vdp.v).
// Plusargs: +cmd=<R#46 hex> +nx=<n> +ny=<n> +hs=<0|1> +bytes=<n>
//           +gap=<clocks between accesses, default 2> +display=1
// Prints "XFER <clocks>": from the R#46 write to CE = 0.
//
// msx_slot.v, vdp_cpu_interface.v, vdp_command_cache.v and
// vdp_vram_interface.v are used unmodified, wired as in
// tangnano20k_vdp_cartridge.v / vdp.v (the CPU reaches the VRAM through the
// command cache). The SDRAM returns read data 8 clocks after the request
// (the next access timing), as in tb_cmd_speed.v. No command runs.
//
// Plusargs:
//   +gap=<n>      clocks between the end of one I/O access and the next
//                 (default 8)
//   +display=1    the display uses access timing A (active display)
//   +refresh=1    one refresh per 5472 clocks (one line)
// Prints one line per measured access:
//   "ACC <scenario> <index> <W|R> <port> <wait clocks>"
// where <wait clocks> counts 85.9MHz clocks from /IORQ going low to /WAIT
// going high.
`timescale 1ps/1ps
module tb_cpu_xfer;
	reg clk = 1'b0;
	always #5820 clk = ~clk;

	reg reset_n = 1'b0;
	reg initial_busy = 1'b1;
	reg ioreq_n = 1'b1, rd_n = 1'b1, wr_n = 1'b1;
	reg [7:0] address = 8'd0;
	reg [7:0] wdata = 8'd0;
	wire [7:0] slot_data;
	wire data_dir;
	wire vdp_wait;
	assign slot_data = !wr_n ? wdata : 8'hZZ;

	wire [2:0] bus_address;
	wire bus_ioreq, bus_write, bus_valid, bus_ready, bus_rdata_en, bus_write_done;
	wire [7:0] bus_wdata, bus_rdata;
	wire bus_is_vdp = bus_ioreq && bus_address <= 3'd4;

	msx_slot u_slot (
		.clk(clk), .initial_busy(initial_busy), .p_slot_reset_n(reset_n),
		.p_slot_ioreq_n(ioreq_n), .p_slot_wr_n(wr_n), .p_slot_rd_n(rd_n),
		.p_slot_address(address), .p_slot_data(slot_data), .p_slot_int(),
		.p_slot_data_dir(data_dir), .p_slot_wait(vdp_wait), .int_n(1'b1),
		.bus_address(bus_address), .bus_ioreq(bus_ioreq),
		.bus_sysctrl_address(), .bus_sysctrl_ioreq(),
		.bus_write(bus_write), .bus_valid(bus_valid),
		.bus_ready(bus_is_vdp ? bus_ready : 1'b1), .bus_wdata(bus_wdata),
		.bus_rdata(bus_rdata), .bus_rdata_en(bus_rdata_en),
		.bus_vdp_write_done(bus_write_done), .dipsw(1'b1)
	);

	wire reg_wr, ce, tr, cwh, hs_mode, ext_cmd, v256k;
	wire [5:0] reg_num;
	wire [7:0] reg_data;
	wire [17:0] cpu_a;
	wire cpu_w, cpu_v, cpu_r, cpu_rde;
	wire [7:0] cpu_wd, cpu_rd;
	wire [3:0] cpu_bank;

	vdp_cpu_interface u_cpu (
		.reset_n(reset_n), .clk(clk),
		.bus_address(bus_address), .bus_ioreq(bus_ioreq), .bus_write(bus_write),
		.bus_valid(bus_valid && bus_is_vdp), .bus_ready(bus_ready),
		.bus_wdata(bus_wdata), .bus_rdata(bus_rdata), .bus_rdata_en(bus_rdata_en),
		.bus_write_done(bus_write_done),
		.vram_address(cpu_a), .vram_write(cpu_w), .vram_valid(cpu_v), .vram_ready(cpu_r),
		.vram_wdata(cpu_wd), .vram_rdata(cpu_rd), .vram_rdata_en(cpu_rde),
		.palette_valid(), .palette_num(), .palette_r(), .palette_g(), .palette_b(),
		.int_n(), .intr_line(1'b0), .intr_frame(1'b0), .intr_command_end(1'b0),
		.clear_line_interrupt(1'b0), .clear_sprite_collision(), .sprite_collision(1'b0),
		.clear_sprite_collision_xy(), .sprite_collision_x(9'd0), .sprite_collision_y(10'd0),
		.clear_sprite_overmap(), .sprite_overmap_enable(), .sprite_overmap(1'b0),
		.sprite_overmap_id(5'd31), .clear_border_detect(), .read_color(),
		.register_write(reg_wr), .register_num(reg_num), .register_data(reg_data),
		.status_command_execute(ce), .status_field(1'b0), .status_border_detect(1'b0),
		.status_hsync(1'b0), .status_vsync(1'b0), .status_transfer_ready(tr), .color_write_hold(cwh),
		.status_color(8'd0), .status_border_position(9'd0),
		.vram_access_mask(1'b0), .force_highspeed(1'b0),
		.reg_screen_mode(), .reg_sprite_magify(), .reg_sprite_16x16(), .reg_display_on(),
		.reg_pattern_name_table_base(), .reg_color_table_base(),
		.reg_pattern_generator_table_base(), .reg_sprite_attribute_table_base(),
		.reg_sprite_pattern_generator_table_base(), .reg_backdrop_color(),
		.reg_sprite_disable(), .reg_color0_opaque(), .reg_50hz_mode(),
		.reg_interleaving_mode(), .reg_interlace_mode(), .reg_212lines_mode(),
		.reg_text_back_color(), .reg_blink_period(), .reg_display_adjust(),
		.reg_interrupt_line(), .reg_vertical_offset(), .reg_scroll_planes(),
		.reg_left_mask(), .reg_yjk_mode(), .reg_yae_mode(), .reg_command_enable(),
		.reg_sprite_priority_shuffle(), .reg_horizontal_offset_l(), .reg_horizontal_offset_h(),
		.reg_command_high_speed_mode(hs_mode), .reg_sprite_nonR23_mode(),
		.reg_interrupt_line_nonR23_mode(), .reg_sprite_mode3(), .reg_ext_palette_mode(),
		.reg_ext_command_mode(ext_cmd), .reg_vram256k_mode(v256k), .reg_sprite16_mode(),
		.reg_flat_interlace_mode(), .reg_cpu_bank(cpu_bank), .reg_bg_bank(),
		.reg_sprite_bank(), .reg_command_src_bank(), .reg_command_dst_bank(),
		.button(2'd0),
		.pulse0(), .pulse1(), .pulse2(), .pulse3(), .pulse4(), .pulse5(), .pulse6(), .pulse7()
	);

	wire [21:0] k_a;
	wire k_v, k_r, k_w, k_rde, k_fs, k_fe;
	wire [7:0] k_wd, k_rd;
	vdp_command u_cmd (
		.reset_n(reset_n), .clk(clk),
		.cache_vram_address(k_a), .cache_vram_valid(k_v), .cache_vram_ready(k_r),
		.cache_vram_write(k_w), .cache_vram_wdata(k_wd), .cache_vram_rdata(k_rd),
		.cache_vram_rdata_en(k_rde), .cache_flush_start(k_fs), .cache_flush_end(k_fe),
		.register_write(reg_wr), .register_num(reg_num), .register_data(reg_data),
		.register_fill_span(1'b0),
		.clear_border_detect(1'b0), .read_color(1'b0),
		.status_command_execute(ce), .status_border_detect(), .status_transfer_ready(tr),
		.color_write_hold(cwh), .status_color(), .status_border_position(),
		.screen_mode(10'b0000001000), .reg_yjk_mode(1'b0), .vram_interleave(1'b0),
		.reg_text_back_color(8'd0), .reg_command_enable(1'b1),
		.reg_command_high_speed_mode(hs_mode), .reg_ext_command_mode(ext_cmd),
		.reg_vram256k_mode(v256k), .reg_command_src_bank(4'd0), .reg_command_dst_bank(4'd0),
		.vram_access_mask(), .intr_command_end()
	);

	wire [21:0] c_a;
	wire c_v, c_r, c_w, c_rde;
	wire [31:0] c_wd, c_rd;
	wire [3:0] c_wm;

	vdp_command_cache u_cache (
		.reset_n(reset_n), .clk(clk), .start(1'b0),
		.cache_vram_address(k_a), .cache_vram_valid(k_v), .cache_vram_ready(k_r),
		.cache_vram_write(k_w), .cache_vram_wdata(k_wd), .cache_vram_rdata(k_rd),
		.cache_vram_rdata_en(k_rde), .cache_flush_start(k_fs), .cache_flush_end(k_fe),
		.cpu_vram_address({ cpu_bank, cpu_a }), .cpu_vram_valid(cpu_v),
		.cpu_vram_ready(cpu_r), .cpu_vram_write(cpu_w), .cpu_vram_wdata(cpu_wd),
		.cpu_vram_rdata(cpu_rd), .cpu_vram_rdata_en(cpu_rde),
		.command_vram_address(c_a), .command_vram_valid(c_v), .command_vram_ready(c_r),
		.command_vram_write(c_w), .command_vram_wdata(c_wd), .command_vram_wdata_mask(c_wm),
		.command_vram_rdata(c_rd), .command_vram_rdata_en(c_rde)
	);

	reg [3:0] h_count = 4'd0;
	reg [12:0] line_count = 13'd0;
	integer display = 0, refresh = 0, gap = 2;
	always @(posedge clk) begin
		h_count <= h_count + 4'd1;
		line_count <= (line_count == 13'd5471) ? 13'd0 : line_count + 13'd1;
	end
	wire screen_valid = (display != 0) && h_count == 4'd1;
	wire pre_refresh = (refresh != 0) && line_count == 13'd100;

	wire [21:2] m_a;
	wire m_v, m_w;
	wire [31:0] m_wd;
	wire [3:0] m_wm;
	reg [31:0] read_pipe [0:7];
	reg [7:0] read_valid = 8'd0;

	vdp_vram_interface u_vram (
		.reset_n(reset_n), .clk(clk), .initial_busy(initial_busy),
		.h_count(h_count), .vram_interleave(1'b0),
		.reg_bg_bank(4'd0), .reg_sprite_bank(4'd0),
		.screen_mode_vram_address(18'h3F000), .screen_mode_vram_valid(screen_valid),
		.screen_mode_vram_rdata(),
		.sprite_vram_address(18'd0), .sprite_vram_valid(1'b0),
		.sprite_vram_rdata(), .sprite_vram_rdata8(),
		.command_vram_address(c_a), .command_vram_valid(c_v), .command_vram_ready(c_r),
		.command_vram_write(c_w), .command_vram_wdata(c_wd), .command_vram_wdata_mask(c_wm),
		.command_vram_rdata(c_rd), .command_vram_rdata_en(c_rde),
		.cpu_vram_address(22'd0), .cpu_vram_valid(1'b0), .cpu_vram_ready(),
		.cpu_vram_write(1'b0), .cpu_vram_wdata(8'd0), .cpu_vram_rdata(),
		.cpu_vram_rdata_en(), .vram_address(m_a), .vram_valid(m_v),
		.vram_write(m_w), .vram_wdata(m_wd), .vram_wdata_mask(m_wm),
		.vram_rdata(read_pipe[7]), .vram_rdata_en(read_valid[7]),
		.pre_vram_refresh(pre_refresh), .vram_refresh()
	);

	integer stage;
	always @(posedge clk) begin
		read_valid <= { read_valid[6:0], m_v && !m_w };
		read_pipe[0] <= { m_a[9:2], m_a[9:2], m_a[9:2], m_a[9:2] };
		for (stage = 1; stage < 8; stage = stage + 1)
			read_pipe[stage] <= read_pipe[stage - 1];
	end

	integer waited;
	task io(input is_write, input [7:0] port, input [7:0] value);
		begin
			@(negedge clk);
			address = port;
			wdata = value;
			ioreq_n = 1'b0;
			if (is_write) wr_n = 1'b0; else rd_n = 1'b0;
			#1;
			waited = 0;
			while (vdp_wait === 1'b1) begin
				@(negedge clk);
				waited = waited + 1;
				if (waited > 200000) begin
					$display("TIMEOUT");
					$finish;
				end
			end
			repeat (2) @(negedge clk);
			ioreq_n = 1'b1;
			wr_n = 1'b1;
			rd_n = 1'b1;
			repeat (gap) @(negedge clk);
		end
	endtask
	task vreg(input [5:0] r, input [7:0] v);
		begin
			io(1, 8'h99, v);
			io(1, 8'h99, { 2'b10, r });
		end
	endtask

	integer i, cmd, nx, ny, hs, nbytes, t46, n;
	always @(posedge clk) n = n + 1;
	reg started = 0;
	always @(posedge clk) if (u_cpu.w_write && u_cpu.ff_port1 && u_cpu.ff_2nd_access &&
	                          u_cpu.ff_bus_wdata == 8'hAE && !started) begin t46 = n; started = 1; end
	initial begin
		n = 0;
		if (!$value$plusargs("cmd=%h", cmd)) cmd = 8'hF0;
		if (!$value$plusargs("nx=%d", nx)) nx = 64;
		if (!$value$plusargs("ny=%d", ny)) ny = 8;
		if (!$value$plusargs("hs=%d", hs)) hs = 0;
		if (!$value$plusargs("bytes=%d", nbytes)) nbytes = 255;
		if (!$value$plusargs("gap=%d", gap)) gap = 2;
		if (!$value$plusargs("display=%d", display)) display = 1;
		repeat (5) @(negedge clk);
		reset_n = 1'b1;
		repeat (5) @(negedge clk);
		initial_busy = 1'b0;
		repeat (20) @(negedge clk);
		io(1, 8'h9C, 8'h00);         // unlock
		vreg(21, 8'h00);             // extended mode
		vreg(20, hs ? 8'h01 : 8'h00);
		vreg(36, 0); vreg(37, 0); vreg(38, 0); vreg(39, 0);
		vreg(40, nx[7:0]); vreg(41, 0); vreg(42, ny[7:0]); vreg(43, 0);
		vreg(45, 0); vreg(12, 0);
		vreg(44, 8'h03);
		vreg(17, 8'hAC);             // indirect R#44, no increment
		vreg(46, cmd[7:0]);
		for (i = 0; i < nbytes; i = i + 1) io(1, 8'h9B, i[7:0] ^ 8'h5A);
		while (ce) @(negedge clk);
		$display("XFER %0d", n - t46);
		$finish;
	end
endmodule
