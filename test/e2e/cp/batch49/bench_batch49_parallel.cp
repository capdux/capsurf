import { nowMs, readVmHwmKb, readCmdline } from "./batch49_helpers";
import { runSuite as runNavigateWindowCookies } from "./test_e2e_navigate_window_cookies";
import { runSuite as runNavigateWindowFrames } from "./test_e2e_navigate_window_frames";
import { runSuite as runNavigationFidelity } from "./test_e2e_navigation_fidelity";
import { runSuite as runNavigatorSendBeacon } from "./test_e2e_navigator_send_beacon";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerNavigateWindowCookies(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigateWindowCookies(19610, "/tmp/e2e-cp-19610", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNavigateWindowFrames(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigateWindowFrames(19611, "/tmp/e2e-cp-19611", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNavigationFidelity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigationFidelity(19612, "/tmp/e2e-cp-19612", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNavigatorSendBeacon(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigatorSendBeacon(19613, "/tmp/e2e-cp-19613", case_filter);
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

    if (matchSuite(suite_filter, "navigate_window_cookies")) {
        th1 = std.Thread.spawn(cfg, workerNavigateWindowCookies, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "navigate_window_frames")) {
        th2 = std.Thread.spawn(cfg, workerNavigateWindowFrames, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "navigation_fidelity")) {
        th3 = std.Thread.spawn(cfg, workerNavigationFidelity, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "navigator_send_beacon")) {
        th4 = std.Thread.spawn(cfg, workerNavigatorSendBeacon, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH49 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  navigate_window_cookies={any}({d}ms,ran={any}) navigate_window_frames={any}({d}ms,ran={any}) navigation_fidelity={any}({d}ms,ran={any}) navigator_send_beacon={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
