import { nowMs, readVmHwmKb, readCmdline } from "./batch68_helpers";
import { runSuite as runWebsocketOutbound } from "./test_e2e_websocket_outbound";
import { runSuite as runWhiteSpacePreLine } from "./test_e2e_white_space_pre_line";
import { runSuite as runWindowGlobalScope } from "./test_e2e_window_global_scope";
import { runSuite as runWindowNavigation } from "./test_e2e_window_navigation";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerWebsocketOutbound(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebsocketOutbound(19686, "/tmp/e2e-cp-19686", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWhiteSpacePreLine(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWhiteSpacePreLine(19687, "/tmp/e2e-cp-19687", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWindowGlobalScope(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWindowGlobalScope(19688, "/tmp/e2e-cp-19688", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWindowNavigation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWindowNavigation(19689, "/tmp/e2e-cp-19689", case_filter);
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

    if (matchSuite(suite_filter, "websocket_outbound")) {
        th1 = std.Thread.spawn(cfg, workerWebsocketOutbound, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "white_space_pre_line")) {
        th2 = std.Thread.spawn(cfg, workerWhiteSpacePreLine, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "window_global_scope")) {
        th3 = std.Thread.spawn(cfg, workerWindowGlobalScope, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "window_navigation")) {
        th4 = std.Thread.spawn(cfg, workerWindowNavigation, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH68 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  websocket_outbound={any}({d}ms,ran={any}) white_space_pre_line={any}({d}ms,ran={any}) window_global_scope={any}({d}ms,ran={any}) window_navigation={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
