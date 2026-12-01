import { nowMs, readVmHwmKb, readCmdline } from "./batch54_helpers";
import { runSuite as runPerformanceNavigationTiming } from "./test_e2e_performance_navigation_timing";
import { runSuite as runPerfResourceTimingBuffer } from "./test_e2e_perf_resource_timing_buffer";
import { runSuite as runPixelFreeShapingFonts } from "./test_e2e_pixel_free_shaping_fonts";
import { runSuite as runPlaceholderPseudoStyle } from "./test_e2e_placeholder_pseudo_style";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerPerformanceNavigationTiming(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPerformanceNavigationTiming(19630, "/tmp/e2e-cp-19630", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPerfResourceTimingBuffer(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPerfResourceTimingBuffer(19631, "/tmp/e2e-cp-19631", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPixelFreeShapingFonts(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPixelFreeShapingFonts(19632, "/tmp/e2e-cp-19632", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPlaceholderPseudoStyle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPlaceholderPseudoStyle(19633, "/tmp/e2e-cp-19633", case_filter);
    res.ms = nowMs() - t0;
}

fn matchSuite(suite_filter: []const u8, name: []const u8): bool {
    if (suite_filter.len == 0) return true;
    return std.mem.indexOf(u8, name, suite_filter) != null;
}

pub fn main() {
    let suite_filter: []const u8 = "";
    let case_filter: []const u8 = "";

    let cmd_buf: [4096]u8 = undefined;
    const cmdline = readCmdline(&cmd_buf);
    let arg_it = std.mem.splitScalar(u8, cmdline, 0);
    while (arg := arg_it.next()) {
        if (std.mem.startsWith(u8, arg, "--suite=")) {
            suite_filter = arg["--suite=".len..];
        } else if (std.mem.startsWith(u8, arg, "--case=")) {
            case_filter = arg["--case=".len..];
        }
    }

    let r1 = ThreadRes{};
    let r2 = ThreadRes{};
    let r3 = ThreadRes{};
    let r4 = ThreadRes{};

    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };
    const p0: i64 = nowMs();

    let th1: (std.Thread)? = null;
    let th2: (std.Thread)? = null;
    let th3: (std.Thread)? = null;
    let th4: (std.Thread)? = null;

    if (matchSuite(suite_filter, "performance_navigation_timing")) {
        th1 = std.Thread.spawn(cfg, workerPerformanceNavigationTiming, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "perf_resource_timing_buffer")) {
        th2 = std.Thread.spawn(cfg, workerPerfResourceTimingBuffer, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "pixel_free_shaping_fonts")) {
        th3 = std.Thread.spawn(cfg, workerPixelFreeShapingFonts, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "placeholder_pseudo_style")) {
        th4 = std.Thread.spawn(cfg, workerPlaceholderPseudoStyle, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH54 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  performance_navigation_timing={any}({d}ms,ran={any}) perf_resource_timing_buffer={any}({d}ms,ran={any}) pixel_free_shaping_fonts={any}({d}ms,ran={any}) placeholder_pseudo_style={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
