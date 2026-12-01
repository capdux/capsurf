import { nowMs, readVmHwmKb, readCmdline } from "./batch96_helpers";
import { runSuite as runBridgeCycleCollect } from "./test_e2e_bridge_cycle_collect";
import { runSuite as runBridgeDefineproperty } from "./test_e2e_bridge_defineproperty";
import { runSuite as runBridgeDomFastpath } from "./test_e2e_bridge_dom_fastpath";
import { runSuite as runBridgeFnLiveness } from "./test_e2e_bridge_fn_liveness";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerBridgeCycleCollect(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeCycleCollect(19798, "/tmp/e2e-cp-19798", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeDefineproperty(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeDefineproperty(19799, "/tmp/e2e-cp-19799", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeDomFastpath(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeDomFastpath(19800, "/tmp/e2e-cp-19800", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeFnLiveness(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeFnLiveness(19801, "/tmp/e2e-cp-19801", case_filter);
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

    if (matchSuite(suite_filter, "bridge_cycle_collect")) {
        th1 = std.Thread.spawn(cfg, workerBridgeCycleCollect, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_defineproperty")) {
        th2 = std.Thread.spawn(cfg, workerBridgeDefineproperty, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_dom_fastpath")) {
        th3 = std.Thread.spawn(cfg, workerBridgeDomFastpath, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_fn_liveness")) {
        th4 = std.Thread.spawn(cfg, workerBridgeFnLiveness, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH96 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  bridge_cycle_collect={any}({d}ms,ran={any}) bridge_defineproperty={any}({d}ms,ran={any}) bridge_dom_fastpath={any}({d}ms,ran={any}) bridge_fn_liveness={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
