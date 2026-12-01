import { nowMs, readVmHwmKb, readCmdline } from "./batch70_helpers";
import { runSuite as runAlertNonThrowing } from "./test_e2e_alert_non_throwing";
import { runSuite as runBrowserClose } from "./test_e2e_browser_close";
import { runSuite as runBrowserContextIframe } from "./test_e2e_browser_context_iframe";
import { runSuite as runBrowserContext } from "./test_e2e_browser_context";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAlertNonThrowing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAlertNonThrowing(19694, "/tmp/e2e-cp-19694", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBrowserClose(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBrowserClose(19695, "/tmp/e2e-cp-19695", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBrowserContextIframe(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBrowserContextIframe(19696, "/tmp/e2e-cp-19696", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBrowserContext(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBrowserContext(19697, "/tmp/e2e-cp-19697", case_filter);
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

    if (matchSuite(suite_filter, "alert_non_throwing")) {
        th1 = std.Thread.spawn(cfg, workerAlertNonThrowing, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "browser_close")) {
        th2 = std.Thread.spawn(cfg, workerBrowserClose, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "browser_context_iframe")) {
        th3 = std.Thread.spawn(cfg, workerBrowserContextIframe, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "browser_context") && !std.mem.eql(u8, suite_filter, "browser_context_iframe")) {
        th4 = std.Thread.spawn(cfg, workerBrowserContext, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH70 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  alert_non_throwing={any}({d}ms,ran={any}) browser_close={any}({d}ms,ran={any}) browser_context_iframe={any}({d}ms,ran={any}) browser_context={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
