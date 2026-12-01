import { nowMs, readVmHwmKb, readCmdline } from "./batch36_helpers";
import { runSuite as runHoistedInlineRebreak } from "./test_e2e_hoisted_inline_rebreak";
import { runSuite as runHoistedOverflowClip } from "./test_e2e_hoisted_overflow_clip";
import { runSuite as runHostileGlobalTimers } from "./test_e2e_hostile_global_timers";
import { runSuite as runHtmlParser } from "./test_e2e_html_parser";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerHoistedInlineRebreak(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHoistedInlineRebreak(19558, "/tmp/e2e-cp-19558", case_filter);
    res.ms = nowMs() - t0;
}

fn workerHoistedOverflowClip(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHoistedOverflowClip(19559, "/tmp/e2e-cp-19559", case_filter);
    res.ms = nowMs() - t0;
}

fn workerHostileGlobalTimers(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHostileGlobalTimers(19560, "/tmp/e2e-cp-19560", case_filter);
    res.ms = nowMs() - t0;
}

fn workerHtmlParser(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHtmlParser(19561, "/tmp/e2e-cp-19561", case_filter);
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

    if (matchSuite(suite_filter, "hoisted_inline_rebreak")) {
        th1 = std.Thread.spawn(cfg, workerHoistedInlineRebreak, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "hoisted_overflow_clip")) {
        th2 = std.Thread.spawn(cfg, workerHoistedOverflowClip, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "hostile_global_timers")) {
        th3 = std.Thread.spawn(cfg, workerHostileGlobalTimers, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "html_parser")) {
        th4 = std.Thread.spawn(cfg, workerHtmlParser, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH36 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  hoisted_inline_rebreak={any}({d}ms,ran={any}) hoisted_overflow_clip={any}({d}ms,ran={any}) hostile_global_timers={any}({d}ms,ran={any}) html_parser={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
