import { nowMs, readVmHwmKb, readCmdline } from "./batch81_helpers";
import { runSuite as runInputNavigationReply } from "./test_e2e_input_navigation_reply";
import { runSuite as runInputReplyOrigin } from "./test_e2e_input_reply_origin";
import { runSuite as runInsertedScriptBake } from "./test_e2e_inserted_script_bake";
import { runSuite as runInsertedScriptCap } from "./test_e2e_inserted_script_cap";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInputNavigationReply(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInputNavigationReply(19738, "/tmp/e2e-cp-19738", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInputReplyOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInputReplyOrigin(19739, "/tmp/e2e-cp-19739", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsertedScriptBake(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptBake(19740, "/tmp/e2e-cp-19740", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsertedScriptCap(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptCap(19741, "/tmp/e2e-cp-19741", case_filter);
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

    if (matchSuite(suite_filter, "input_navigation_reply")) {
        th1 = std.Thread.spawn(cfg, workerInputNavigationReply, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "input_reply_origin")) {
        th2 = std.Thread.spawn(cfg, workerInputReplyOrigin, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inserted_script_bake")) {
        th3 = std.Thread.spawn(cfg, workerInsertedScriptBake, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inserted_script_cap")) {
        th4 = std.Thread.spawn(cfg, workerInsertedScriptCap, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH81 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  input_navigation_reply={any}({d}ms,ran={any}) input_reply_origin={any}({d}ms,ran={any}) inserted_script_bake={any}({d}ms,ran={any}) inserted_script_cap={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
