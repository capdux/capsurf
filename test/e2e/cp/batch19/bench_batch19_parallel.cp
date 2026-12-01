import { nowMs, readVmHwmKb, readCmdline } from "./batch19_helpers";
import { runSuite as runAbsposEscapesOverflowClip } from "./test_e2e_abspos_escapes_overflow_clip";
import { runSuite as runAcceptEncoding } from "./test_e2e_accept_encoding";
import { runSuite as runAccessibility } from "./test_e2e_accessibility";
import { runSuite as runAccessibilityLiveSelect } from "./test_e2e_accessibility_live_select";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAbsposEscapesOverflowClip(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAbsposEscapesOverflowClip(19460, "/tmp/e2e-cp-19460", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAcceptEncoding(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAcceptEncoding(19461, "/tmp/e2e-cp-19461", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAccessibility(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAccessibility(19462, "/tmp/e2e-cp-19462", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAccessibilityLiveSelect(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAccessibilityLiveSelect(19463, "/tmp/e2e-cp-19463", case_filter);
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

    if (matchSuite(suite_filter, "abspos_escapes_overflow_clip")) {
        th1 = std.Thread.spawn(cfg, workerAbsposEscapesOverflowClip, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "accept_encoding")) {
        th2 = std.Thread.spawn(cfg, workerAcceptEncoding, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "accessibility") && !std.mem.eql(u8, suite_filter, "accessibility_live_select")) {
        th3 = std.Thread.spawn(cfg, workerAccessibility, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "accessibility_live_select")) {
        th4 = std.Thread.spawn(cfg, workerAccessibilityLiveSelect, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH19 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  abspos_escapes_overflow_clip={any}({d}ms,ran={any}) accept_encoding={any}({d}ms,ran={any}) accessibility={any}({d}ms,ran={any}) accessibility_live_select={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
