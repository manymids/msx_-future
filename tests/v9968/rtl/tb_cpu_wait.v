// Measures how long HRA!'s V9968 cartridge holds the Z80 with /WAIT on an
// I/O access, for the emulator's WAIT model (VDP.cc, setting v9968_wait).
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
module tb_cpu_wait;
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
		.register_write(), .register_num(), .register_data(),
		.status_command_execute(1'b0), .status_field(1'b0), .status_border_detect(1'b0),
		.status_hsync(1'b0), .status_vsync(1'b0), .status_transfer_ready(1'b0), .color_write_hold(1'b0),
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
		.reg_command_high_speed_mode(), .reg_sprite_nonR23_mode(),
		.reg_interrupt_line_nonR23_mode(), .reg_sprite_mode3(), .reg_ext_palette_mode(),
		.reg_ext_command_mode(), .reg_vram256k_mode(), .reg_sprite16_mode(),
		.reg_flat_interlace_mode(), .reg_cpu_bank(cpu_bank), .reg_bg_bank(),
		.reg_sprite_bank(), .reg_command_src_bank(), .reg_command_dst_bank(),
		.button(2'd0),
		.pulse0(), .pulse1(), .pulse2(), .pulse3(), .pulse4(), .pulse5(), .pulse6(), .pulse7()
	);

	wire [21:0] c_a;
	wire c_v, c_r, c_w, c_rde;
	wire [31:0] c_wd, c_rd;
	wire [3:0] c_wm;

	vdp_command_cache u_cache (
		.reset_n(reset_n), .clk(clk), .start(1'b0),
		.cache_vram_address(22'd0), .cache_vram_valid(1'b0), .cache_vram_ready(),
		.cache_vram_write(1'b0), .cache_vram_wdata(8'd0), .cache_vram_rdata(),
		.cache_vram_rdata_en(), .cache_flush_start(1'b0), .cache_flush_end(),
		.cpu_vram_address({ cpu_bank, cpu_a }), .cpu_vram_valid(cpu_v),
		.cpu_vram_ready(cpu_r), .cpu_vram_write(cpu_w), .cpu_vram_wdata(cpu_wd),
		.cpu_vram_rdata(cpu_rd), .cpu_vram_rdata_en(cpu_rde),
		.command_vram_address(c_a), .command_vram_valid(c_v), .command_vram_ready(c_r),
		.command_vram_write(c_w), .command_vram_wdata(c_wd), .command_vram_wdata_mask(c_wm),
		.command_vram_rdata(c_rd), .command_vram_rdata_en(c_rde)
	);

	reg [3:0] h_count = 4'd0;
	reg [12:0] line_count = 13'd0;
	integer display = 0, refresh = 0, gap = 8;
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
	reg [8*8-1:0] scen;

	// One I/O access as the Z80 makes it: /IORQ and /RD or /WR go low
	// together; the access ends 2 clocks after /WAIT goes high.
	task io(input is_write, input [7:0] port, input [7:0] value, input integer idx);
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
				if (waited > 100000) begin
					$display("TIMEOUT");
					$finish;
				end
			end
			if (idx >= 0)
				$display("ACC %0s %0d %s %02h %0d", scen, idx, is_write ? "W" : "R", port, waited);
			repeat (2) @(negedge clk);
			ioreq_n = 1'b1;
			wr_n = 1'b1;
			rd_n = 1'b1;
			repeat (gap) @(negedge clk);
		end
	endtask

	task set_addr(input [13:0] a, input is_write);
		begin
			io(1, 8'h99, a[7:0], -1);
			io(1, 8'h99, { 1'b0, is_write, a[13:8] }, -1);
		end
	endtask

	integer i;
	initial begin
		if (!$value$plusargs("gap=%d", gap)) gap = 8;
		if (!$value$plusargs("display=%d", display)) display = 0;
		if (!$value$plusargs("refresh=%d", refresh)) refresh = 0;
		repeat (5) @(negedge clk);
		reset_n = 1'b1;
		repeat (5) @(negedge clk);
		initial_busy = 1'b0;
		repeat (20) @(negedge clk);

		// register writes (port #99, #9B), status read (#99), port #9C
		scen = "reg";
		for (i = 0; i < 4; i = i + 1) io(1, 8'h99, 8'h00, i);
		for (i = 0; i < 2; i = i + 1) io(1, 8'h9B, 8'h00, i);
		for (i = 0; i < 4; i = i + 1) io(0, 8'h99, 8'h00, i);
		io(0, 8'h9C, 8'h00, 0);
		io(1, 8'h9A, 8'h00, 0);

		// sequential VRAM writes (OTIR)
		scen = "wseq";
		set_addr(14'h0100, 1);
		for (i = 0; i < 64; i = i + 1) io(1, 8'h98, i[7:0], i);
		repeat (2000) @(negedge clk);

		// sequential VRAM reads (INIR)
		scen = "rseq";
		set_addr(14'h0100, 0);
		for (i = 0; i < 64; i = i + 1) io(0, 8'h98, 8'h00, i);
		repeat (2000) @(negedge clk);

		// write then read back the same address (OUT, then set address, IN)
		scen = "wr";
		for (i = 0; i < 8; i = i + 1) begin
			set_addr(14'h0200 + i * 64, 1);
			io(1, 8'h98, 8'h55, i);
			set_addr(14'h0200 + i * 64, 0);
			io(0, 8'h98, 8'h00, i);
		end
		// scattered writes and reads: every access a new cache line, dirty
		// lines evicted (writes) and written back before a read (reads)
		scen = "scat";
		for (i = 0; i < 24; i = i + 1) begin
			set_addr((i * 1237) & 14'h3FFF, 1);
			io(1, 8'h98, i[7:0], i);
			io(1, 8'h98, i[7:0], i);
		end
		for (i = 0; i < 24; i = i + 1) begin
			set_addr((i * 2903 + 5) & 14'h3FFF, 0);
			io(0, 8'h98, 8'h00, i);
		end

		// a pause of about the cache's idle time between writes
		scen = "idle";
		set_addr(14'h0800, 1);
		for (i = 0; i < 24; i = i + 1) begin
			io(1, 8'h98, i[7:0], i);
			repeat (230 + i * 3) @(negedge clk);
		end
		$display("DONE");
		$finish;
	end
endmodule
