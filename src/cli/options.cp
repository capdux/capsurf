// src/cli/options.cp
// Command-line argument parsing and configuration for CapSurf
// Supports Chromium CDP flags plus Moli-style `fetch` / `serve` subcommands,
// `--dump`, `--wait`, `--wait-selector`, `--eval`, `--layout`, and `--resource`.

import { extractJsonInt } from "../cdp/types.cp";
import { read } from "../cdp/server.cp";
import { DumpFormat, WaitUntil, LayoutPolicy, ResourcePolicy, parseDumpFormat, parseWaitUntil } from "../actor/protocol.cp";

let g_cmdline_buf: [4096]u8 = [0; 4096];

pub enum CliMode {
    serve,
    fetch,
    demo,
    daemon,
}

pub struct CliOptions {
    mode: CliMode = CliMode.serve;
    port: u16 = 9222;
    address: []const u8 = "127.0.0.1";
    headless: bool = true;
    window_width: u32 = 1280;
    window_height: u32 = 720;
    user_data_dir: []const u8 = "";
    url: []const u8 = "about:blank";
    show_help: bool = false;
    show_version: bool = false;
    is_demo: bool = false;
    wba_jwk: []const u8 = "";
    wba_signature_agent: []const u8 = "";
    dump_format: DumpFormat = DumpFormat.none;
    wait_until: WaitUntil = WaitUntil.done;
    wait_selector: []const u8 = "";
    eval_expr: []const u8 = "";
    with_frames: bool = false;
    output_file: []const u8 = "";
    layout_policy: LayoutPolicy = LayoutPolicy.mock;
    resource_policy: ResourcePolicy = ResourcePolicy{};
    socket_path: []const u8 = "";
    max_tabs: u32 = 16;
    tab_mem_mb: u32 = 25;
    tab_timeout_ms: u32 = 30000;

    static fn parseFromArgs(args: []const []const u8): CliOptions {
        let opts = CliOptions{};
        let i: usize = 0;
        while (i < args.len) : (i += 1) {
            const arg = args[i];
            if (arg.len == 0) continue;

            if (i == 0 && std.mem.eql(u8, arg, "fetch")) {
                opts.mode = CliMode.fetch;
                continue;
            }
            if (i == 0 && std.mem.eql(u8, arg, "serve")) {
                opts.mode = CliMode.serve;
                continue;
            }

            if (std.mem.eql(u8, arg, "--demo")) {
                opts.is_demo = true;
                opts.mode = CliMode.demo;
                continue;
            }
            if (std.mem.eql(u8, arg, "--daemon")) {
                opts.mode = CliMode.daemon;
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--socket=")) {
                opts.socket_path = arg["--socket=".len..];
                continue;
            }
            if (std.mem.eql(u8, arg, "--socket") && i + 1 < args.len) {
                i += 1;
                opts.socket_path = args[i];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--max-tabs=")) {
                const val_str = arg["--max-tabs=".len..];
                if (n := std.fmt.parseInt(u32, val_str, 10) catch null) {
                    if (n > 0) opts.max_tabs = n;
                }
                continue;
            }
            if (std.mem.eql(u8, arg, "--max-tabs") && i + 1 < args.len) {
                i += 1;
                if (n := std.fmt.parseInt(u32, args[i], 10) catch null) {
                    if (n > 0) opts.max_tabs = n;
                }
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--tab-mem-mb=")) {
                const val_str = arg["--tab-mem-mb=".len..];
                if (n := std.fmt.parseInt(u32, val_str, 10) catch null) {
                    if (n > 0) opts.tab_mem_mb = n;
                }
                continue;
            }
            if (std.mem.eql(u8, arg, "--tab-mem-mb") && i + 1 < args.len) {
                i += 1;
                if (n := std.fmt.parseInt(u32, args[i], 10) catch null) {
                    if (n > 0) opts.tab_mem_mb = n;
                }
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--tab-timeout-ms=")) {
                const val_str = arg["--tab-timeout-ms=".len..];
                if (n := std.fmt.parseInt(u32, val_str, 10) catch null) {
                    if (n > 0) opts.tab_timeout_ms = n;
                }
                continue;
            }
            if (std.mem.eql(u8, arg, "--tab-timeout-ms") && i + 1 < args.len) {
                i += 1;
                if (n := std.fmt.parseInt(u32, args[i], 10) catch null) {
                    if (n > 0) opts.tab_timeout_ms = n;
                }
                continue;
            }

            if (std.mem.eql(u8, arg, "--help") || std.mem.eql(u8, arg, "-h")) {
                opts.show_help = true;
                continue;
            }
            if (std.mem.eql(u8, arg, "--version") || std.mem.eql(u8, arg, "-v")) {
                opts.show_version = true;
                continue;
            }
            if (std.mem.eql(u8, arg, "--layout")) {
                opts.layout_policy = LayoutPolicy.on_demand;
                continue;
            }
            if (std.mem.eql(u8, arg, "--resource")) {
                opts.resource_policy = ResourcePolicy.allResources();
                continue;
            }
            if (std.mem.eql(u8, arg, "--image")) {
                opts.resource_policy.fetch_images = true;
                continue;
            }
            if (std.mem.eql(u8, arg, "--font")) {
                opts.resource_policy.fetch_fonts = true;
                continue;
            }
            if (std.mem.eql(u8, arg, "--with-frames")) {
                opts.with_frames = true;
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--dump=")) {
                opts.dump_format = parseDumpFormat(arg["--dump=".len..]);
                opts.mode = CliMode.fetch;
                continue;
            }
            if (std.mem.eql(u8, arg, "--dump")) {
                if (i + 1 < args.len && !std.mem.startsWith(u8, args[i + 1], "-")) {
                    const next = args[i + 1];
                    const is_fmt = std.mem.eql(u8, next, "markdown") || std.mem.eql(u8, next, "html") ||
                        std.mem.eql(u8, next, "text") || std.mem.eql(u8, next, "json") ||
                        std.mem.eql(u8, next, "ax") || std.mem.eql(u8, next, "semantic") ||
                        std.mem.eql(u8, next, "screenshot") || std.mem.eql(u8, next, "screenshot-full") ||
                        std.mem.eql(u8, next, "pdf");
                    if (is_fmt) {
                        i += 1;
                        opts.dump_format = parseDumpFormat(next);
                    } else {
                        opts.dump_format = DumpFormat.markdown;
                    }
                } else {
                    opts.dump_format = DumpFormat.markdown;
                }
                opts.mode = CliMode.fetch;
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--screenshot=")) {
                opts.dump_format = DumpFormat.screenshot;
                opts.output_file = arg["--screenshot=".len..];
                opts.mode = CliMode.fetch;
                continue;
            }
            if (std.mem.eql(u8, arg, "--screenshot")) {
                opts.dump_format = DumpFormat.screenshot;
                opts.mode = CliMode.fetch;
                if (i + 1 < args.len && !std.mem.startsWith(u8, args[i + 1], "-")) {
                    i += 1;
                    opts.output_file = args[i];
                }
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--wait=")) {
                opts.wait_until = parseWaitUntil(arg["--wait=".len..]);
                continue;
            }
            if (std.mem.eql(u8, arg, "--wait") && i + 1 < args.len) {
                i += 1;
                opts.wait_until = parseWaitUntil(args[i]);
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--wait-selector=")) {
                opts.wait_selector = arg["--wait-selector=".len..];
                continue;
            }
            if (std.mem.eql(u8, arg, "--wait-selector") && i + 1 < args.len) {
                i += 1;
                opts.wait_selector = args[i];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--eval=")) {
                opts.eval_expr = arg["--eval=".len..];
                opts.mode = CliMode.fetch;
                continue;
            }
            if (std.mem.eql(u8, arg, "--eval") && i + 1 < args.len) {
                i += 1;
                opts.eval_expr = args[i];
                opts.mode = CliMode.fetch;
                continue;
            }
            if ((std.mem.eql(u8, arg, "-o") || std.mem.eql(u8, arg, "--output")) && i + 1 < args.len) {
                i += 1;
                opts.output_file = args[i];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--remote-debugging-port=")) {
                const val_str = arg["--remote-debugging-port=".len..];
                if (p := std.fmt.parseInt(u16, val_str, 10) catch null) {
                    opts.port = p;
                }
                continue;
            }
            if (std.mem.eql(u8, arg, "--remote-debugging-port")) {
                if (i + 1 < args.len) {
                    i += 1;
                    if (p := std.fmt.parseInt(u16, args[i], 10) catch null) {
                        opts.port = p;
                    }
                }
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--remote-debugging-address=")) {
                opts.address = arg["--remote-debugging-address=".len..];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--window-size=")) {
                const val_str = arg["--window-size=".len..];
                if (comma := std.mem.indexOfScalar(u8, val_str, ',')) {
                    const w_str = val_str[0..comma];
                    const h_str = val_str[comma + 1..];
                    const w = std.fmt.parseInt(u32, w_str, 10) catch 1280;
                    const h = std.fmt.parseInt(u32, h_str, 10) catch 720;
                    opts.window_width = w;
                    opts.window_height = h;
                }
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--user-data-dir=")) {
                opts.user_data_dir = arg["--user-data-dir=".len..];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--wba-jwk=")) {
                opts.wba_jwk = arg["--wba-jwk=".len..];
                continue;
            }
            if (std.mem.startsWith(u8, arg, "--wba-signature-agent=")) {
                opts.wba_signature_agent = arg["--wba-signature-agent=".len..];
                continue;
            }
            if (std.mem.eql(u8, arg, "--headless") || std.mem.startsWith(u8, arg, "--headless=")) {
                opts.headless = true;
                continue;
            }
            // Safely ignored standard Chromium flags:
            if (std.mem.eql(u8, arg, "--no-sandbox") ||
                std.mem.eql(u8, arg, "--disable-gpu") ||
                std.mem.eql(u8, arg, "--disable-setuid-sandbox") ||
                std.mem.eql(u8, arg, "--disable-dev-shm-usage") ||
                std.mem.eql(u8, arg, "--no-first-run")) {
                continue;
            }
            // Positional argument: URL
            if (!std.mem.startsWith(u8, arg, "-")) {
                opts.url = arg;
            }
        }
        return opts;
    }

    /// Read CLI options directly from Linux `/proc/self/cmdline`
    static fn parseFromProcess(): CliOptions {
        const fd = std.c.open("/proc/self/cmdline", .{});
        if (fd < 0) return CliOptions{};
        defer * = std.c.close(fd);

        const bytes_read = read(fd, &g_cmdline_buf, g_cmdline_buf.len);
        if (bytes_read <= 0) return CliOptions{};
        const u_bytes_read: usize = @intCast(bytes_read);

        let args_arr: [64][]const u8 = [""; 64];
        let arg_count: usize = 0;

        let start: usize = 0;
        let idx: usize = 0;
        let is_first = true;
        while (idx < u_bytes_read) : (idx += 1) {
            if (g_cmdline_buf[idx] == 0) {
                if (!is_first && idx > start && arg_count < 64) {
                    args_arr[arg_count] = g_cmdline_buf[start..idx];
                    arg_count += 1;
                }
                is_first = false;
                start = idx + 1;
            }
        }
        return CliOptions.parseFromArgs(args_arr[0..arg_count]);
    }
}
