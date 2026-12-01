import { nowMs, readVmHwmKb, readCmdline } from "./batch84_helpers";
import { runSuite as runInternalsNotGlobal } from "./test_e2e_internals_not_global";
import { runSuite as runIntersectionObserver } from "./test_e2e_intersection_observer";
import { runSuite as runIntrinsicSizing } from "./test_e2e_intrinsic_sizing";
import { runSuite as runIsolateKill } from "./test_e2e_isolate_kill";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInternalsNotGlobal(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInternalsNotGlobal(19750, "/tmp/e2e-cp-19750", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIntersectionObserver(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIntersectionObserver(19751, "/tmp/e2e-cp-19751", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIntrinsicSizing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIntrinsicSizing(19752, "/tmp/e2e-cp-19752", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIsolateKill(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIsolateKill(19753, "/tmp/e2e-cp-19753", case_filter);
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

    if (matchSuite(suite_filter, "internals_not_global")) {
        th1 = std.Thread.spawn(cfg, workerInternalsNotGlobal, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "intersection_observer")) {
        th2 = std.Thread.spawn(cfg, workerIntersectionObserver, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "intrinsic_sizing")) {
        th3 = std.Thread.spawn(cfg, workerIntrinsicSizing, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "isolate_kill")) {
        th4 = std.Thread.spawn(cfg, workerIsolateKill, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH84 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  internals_not_global={any}({d}ms,ran={any}) intersection_observer={any}({d}ms,ran={any}) intrinsic_sizing={any}({d}ms,ran={any}) isolate_kill={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
