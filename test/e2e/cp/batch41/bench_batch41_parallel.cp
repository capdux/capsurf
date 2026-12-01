import { nowMs, readVmHwmKb, readCmdline } from "./batch41_helpers";
import { runSuite as runInlineMetricsRegressions } from "./test_e2e_inline_metrics_regressions";
import { runSuite as runInlineOpacity } from "./test_e2e_inline_opacity";
import { runSuite as runInlinePositioningRegressions } from "./test_e2e_inline_positioning_regressions";
import { runSuite as runInlineSpanWhiteSpace } from "./test_e2e_inline_span_white_space";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInlineMetricsRegressions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineMetricsRegressions(19578, "/tmp/e2e-cp-19578", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlineOpacity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineOpacity(19579, "/tmp/e2e-cp-19579", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlinePositioningRegressions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlinePositioningRegressions(19580, "/tmp/e2e-cp-19580", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlineSpanWhiteSpace(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineSpanWhiteSpace(19581, "/tmp/e2e-cp-19581", case_filter);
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

    if (matchSuite(suite_filter, "inline_metrics_regressions")) {
        th1 = std.Thread.spawn(cfg, workerInlineMetricsRegressions, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_opacity")) {
        th2 = std.Thread.spawn(cfg, workerInlineOpacity, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_positioning_regressions")) {
        th3 = std.Thread.spawn(cfg, workerInlinePositioningRegressions, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_span_white_space")) {
        th4 = std.Thread.spawn(cfg, workerInlineSpanWhiteSpace, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH41 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  inline_metrics_regressions={any}({d}ms,ran={any}) inline_opacity={any}({d}ms,ran={any}) inline_positioning_regressions={any}({d}ms,ran={any}) inline_span_white_space={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
