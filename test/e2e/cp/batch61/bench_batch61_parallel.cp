import { nowMs, readVmHwmKb, readCmdline } from "./batch61_helpers";
import { runSuite as runSealedOutboundIdentity } from "./test_e2e_sealed_outbound_identity";
import { runSuite as runSelectDefaultSubmit } from "./test_e2e_select_default_submit";
import { runSuite as runSessionDeadlines } from "./test_e2e_session_deadlines";
import { runSuite as runSessionOutbound } from "./test_e2e_session_outbound";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSealedOutboundIdentity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSealedOutboundIdentity(19658, "/tmp/e2e-cp-19658", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSelectDefaultSubmit(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSelectDefaultSubmit(19659, "/tmp/e2e-cp-19659", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSessionDeadlines(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSessionDeadlines(19660, "/tmp/e2e-cp-19660", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSessionOutbound(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSessionOutbound(19661, "/tmp/e2e-cp-19661", case_filter);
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

    if (matchSuite(suite_filter, "sealed_outbound_identity")) {
        th1 = std.Thread.spawn(cfg, workerSealedOutboundIdentity, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "select_default_submit")) {
        th2 = std.Thread.spawn(cfg, workerSelectDefaultSubmit, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "session_deadlines")) {
        th3 = std.Thread.spawn(cfg, workerSessionDeadlines, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "session_outbound")) {
        th4 = std.Thread.spawn(cfg, workerSessionOutbound, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH61 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  sealed_outbound_identity={any}({d}ms,ran={any}) select_default_submit={any}({d}ms,ran={any}) session_deadlines={any}({d}ms,ran={any}) session_outbound={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
