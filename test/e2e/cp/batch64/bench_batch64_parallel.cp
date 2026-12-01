import { nowMs, readVmHwmKb, readCmdline } from "./batch64_helpers";
import { runSuite as runTextSetters } from "./test_e2e_text_setters";
import { runSuite as runThemeFlipRepaint } from "./test_e2e_theme_flip_repaint";
import { runSuite as runTimerWheel } from "./test_e2e_timer_wheel";
import { runSuite as runTimerWheelForeignClear } from "./test_e2e_timer_wheel_foreign_clear";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerTextSetters(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTextSetters(19670, "/tmp/e2e-cp-19670", case_filter);
    res.ms = nowMs() - t0;
}

fn workerThemeFlipRepaint(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runThemeFlipRepaint(19671, "/tmp/e2e-cp-19671", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTimerWheel(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTimerWheel(19672, "/tmp/e2e-cp-19672", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTimerWheelForeignClear(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTimerWheelForeignClear(19673, "/tmp/e2e-cp-19673", case_filter);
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

    if (matchSuite(suite_filter, "text_setters")) {
        th1 = std.Thread.spawn(cfg, workerTextSetters, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "theme_flip_repaint")) {
        th2 = std.Thread.spawn(cfg, workerThemeFlipRepaint, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "timer_wheel")) {
        th3 = std.Thread.spawn(cfg, workerTimerWheel, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "timer_wheel_foreign_clear")) {
        th4 = std.Thread.spawn(cfg, workerTimerWheelForeignClear, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH64 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  text_setters={any}({d}ms,ran={any}) theme_flip_repaint={any}({d}ms,ran={any}) timer_wheel={any}({d}ms,ran={any}) timer_wheel_foreign_clear={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
