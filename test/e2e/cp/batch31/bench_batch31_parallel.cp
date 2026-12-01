import { nowMs, readVmHwmKb, readCmdline } from "./batch31_helpers";
import { runSuite as runEvalAcrossNavigation } from "./test_e2e_eval_across_navigation";
import { runSuite as runEvalDuringNavigate } from "./test_e2e_eval_during_navigate";
import { runSuite as runEvaluateNativeThrow } from "./test_e2e_evaluate_native_throw";
import { runSuite as runEventHandlerIdl } from "./test_e2e_event_handler_idl";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerEvalAcrossNavigation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEvalAcrossNavigation(19538, "/tmp/e2e-cp-19538", case_filter);
    res.ms = nowMs() - t0;
}

fn workerEvalDuringNavigate(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEvalDuringNavigate(19539, "/tmp/e2e-cp-19539", case_filter);
    res.ms = nowMs() - t0;
}

fn workerEvaluateNativeThrow(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEvaluateNativeThrow(19540, "/tmp/e2e-cp-19540", case_filter);
    res.ms = nowMs() - t0;
}

fn workerEventHandlerIdl(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEventHandlerIdl(19541, "/tmp/e2e-cp-19541", case_filter);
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

    if (matchSuite(suite_filter, "eval_across_navigation")) {
        th1 = std.Thread.spawn(cfg, workerEvalAcrossNavigation, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "eval_during_navigate")) {
        th2 = std.Thread.spawn(cfg, workerEvalDuringNavigate, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "evaluate_native_throw")) {
        th3 = std.Thread.spawn(cfg, workerEvaluateNativeThrow, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "event_handler_idl")) {
        th4 = std.Thread.spawn(cfg, workerEventHandlerIdl, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH31 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  eval_across_navigation={any}({d}ms,ran={any}) eval_during_navigate={any}({d}ms,ran={any}) evaluate_native_throw={any}({d}ms,ran={any}) event_handler_idl={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
