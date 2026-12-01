import { nowMs, readVmHwmKb, readCmdline } from "./batch65_helpers";
import { runSuite as runTldrawAppShell } from "./test_e2e_tldraw_app_shell";
import { runSuite as runTransitionReusedNodeSlot } from "./test_e2e_transition_reused_node_slot";
import { runSuite as runTrustedEvents } from "./test_e2e_trusted_events";
import { runSuite as runTrustedFetchIntrinsic } from "./test_e2e_trusted_fetch_intrinsic";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerTldrawAppShell(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTldrawAppShell(19674, "/tmp/e2e-cp-19674", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTransitionReusedNodeSlot(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTransitionReusedNodeSlot(19675, "/tmp/e2e-cp-19675", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTrustedEvents(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTrustedEvents(19676, "/tmp/e2e-cp-19676", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTrustedFetchIntrinsic(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTrustedFetchIntrinsic(19677, "/tmp/e2e-cp-19677", case_filter);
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

    if (matchSuite(suite_filter, "tldraw_app_shell")) {
        th1 = std.Thread.spawn(cfg, workerTldrawAppShell, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "transition_reused_node_slot")) {
        th2 = std.Thread.spawn(cfg, workerTransitionReusedNodeSlot, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "trusted_events")) {
        th3 = std.Thread.spawn(cfg, workerTrustedEvents, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "trusted_fetch_intrinsic")) {
        th4 = std.Thread.spawn(cfg, workerTrustedFetchIntrinsic, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH65 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  tldraw_app_shell={any}({d}ms,ran={any}) transition_reused_node_slot={any}({d}ms,ran={any}) trusted_events={any}({d}ms,ran={any}) trusted_fetch_intrinsic={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
