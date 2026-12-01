import { nowMs, readVmHwmKb, readCmdline } from "./batch56_helpers";
import { runSuite as runRafWrapReentrancy } from "./test_e2e_raf_wrap_reentrancy";
import { runSuite as runRedirectPerHopGating } from "./test_e2e_redirect_per_hop_gating";
import { runSuite as runReentrantNewFunctionScope } from "./test_e2e_reentrant_new_function_scope";
import { runSuite as runRehomedFixedPaintParent } from "./test_e2e_rehomed_fixed_paint_parent";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerRafWrapReentrancy(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRafWrapReentrancy(19638, "/tmp/e2e-cp-19638", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRedirectPerHopGating(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRedirectPerHopGating(19639, "/tmp/e2e-cp-19639", case_filter);
    res.ms = nowMs() - t0;
}

fn workerReentrantNewFunctionScope(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runReentrantNewFunctionScope(19640, "/tmp/e2e-cp-19640", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRehomedFixedPaintParent(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRehomedFixedPaintParent(19641, "/tmp/e2e-cp-19641", case_filter);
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

    if (matchSuite(suite_filter, "raf_wrap_reentrancy")) {
        th1 = std.Thread.spawn(cfg, workerRafWrapReentrancy, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "redirect_per_hop_gating")) {
        th2 = std.Thread.spawn(cfg, workerRedirectPerHopGating, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "reentrant_new_function_scope")) {
        th3 = std.Thread.spawn(cfg, workerReentrantNewFunctionScope, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "rehomed_fixed_paint_parent")) {
        th4 = std.Thread.spawn(cfg, workerRehomedFixedPaintParent, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH56 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  raf_wrap_reentrancy={any}({d}ms,ran={any}) redirect_per_hop_gating={any}({d}ms,ran={any}) reentrant_new_function_scope={any}({d}ms,ran={any}) rehomed_fixed_paint_parent={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
