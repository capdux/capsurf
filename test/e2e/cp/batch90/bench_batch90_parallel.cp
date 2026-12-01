import { nowMs, readVmHwmKb, readCmdline } from "./batch90_helpers";
import { runSuite as runSvgDynamicTextUpgrade } from "./test_e2e_svg_dynamic_text_upgrade";
import { runSuite as runSvgGeometryLength } from "./test_e2e_svg_geometry_length";
import { runSuite as runSvgPaintFidelity } from "./test_e2e_svg_paint_fidelity";
import { runSuite as runSvgRatioSizing } from "./test_e2e_svg_ratio_sizing";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSvgDynamicTextUpgrade(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgDynamicTextUpgrade(19774, "/tmp/e2e-cp-19774", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgGeometryLength(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgGeometryLength(19775, "/tmp/e2e-cp-19775", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgPaintFidelity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgPaintFidelity(19776, "/tmp/e2e-cp-19776", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgRatioSizing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgRatioSizing(19777, "/tmp/e2e-cp-19777", case_filter);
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

    if (matchSuite(suite_filter, "svg_dynamic_text_upgrade")) {
        th1 = std.Thread.spawn(cfg, workerSvgDynamicTextUpgrade, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_geometry_length")) {
        th2 = std.Thread.spawn(cfg, workerSvgGeometryLength, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_paint_fidelity")) {
        th3 = std.Thread.spawn(cfg, workerSvgPaintFidelity, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_ratio_sizing")) {
        th4 = std.Thread.spawn(cfg, workerSvgRatioSizing, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH90 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  svg_dynamic_text_upgrade={any}({d}ms,ran={any}) svg_geometry_length={any}({d}ms,ran={any}) svg_paint_fidelity={any}({d}ms,ran={any}) svg_ratio_sizing={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
