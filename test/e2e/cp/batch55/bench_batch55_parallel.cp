import { nowMs, readVmHwmKb, readCmdline } from "./batch55_helpers";
import { runSuite as runPositionedRootHoist } from "./test_e2e_positioned_root_hoist";
import { runSuite as runPostLoadSettle } from "./test_e2e_post_load_settle";
import { runSuite as runPostMessageOrigin } from "./test_e2e_post_message_origin";
import { runSuite as runRafOverrunFrameGap } from "./test_e2e_raf_overrun_frame_gap";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerPositionedRootHoist(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPositionedRootHoist(19634, "/tmp/e2e-cp-19634", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPostLoadSettle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPostLoadSettle(19635, "/tmp/e2e-cp-19635", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPostMessageOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPostMessageOrigin(19636, "/tmp/e2e-cp-19636", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRafOverrunFrameGap(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRafOverrunFrameGap(19637, "/tmp/e2e-cp-19637", case_filter);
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

    if (matchSuite(suite_filter, "positioned_root_hoist")) {
        th1 = std.Thread.spawn(cfg, workerPositionedRootHoist, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "post_load_settle")) {
        th2 = std.Thread.spawn(cfg, workerPostLoadSettle, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "post_message_origin")) {
        th3 = std.Thread.spawn(cfg, workerPostMessageOrigin, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "raf_overrun_frame_gap")) {
        th4 = std.Thread.spawn(cfg, workerRafOverrunFrameGap, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH55 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  positioned_root_hoist={any}({d}ms,ran={any}) post_load_settle={any}({d}ms,ran={any}) post_message_origin={any}({d}ms,ran={any}) raf_overrun_frame_gap={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
