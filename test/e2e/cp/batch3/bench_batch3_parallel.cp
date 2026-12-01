import { nowMs, readVmHwmKb, readCmdline } from "./batch3_helpers";
import { runSuite as runDialog } from "./test_e2e_dialog_methods";
import { runSuite as runXpath } from "./test_e2e_xpath";
import { runSuite as runShadow } from "./test_e2e_shadow_dom";
import { runSuite as runFetchHeaders } from "./test_e2e_fetch_init_headers";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerDialog(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDialog(19890, "/tmp/e2e-cp-19890", case_filter);
    res.ms = nowMs() - t0;
}

fn workerXpath(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runXpath(19891, "/tmp/e2e-cp-19891", case_filter);
    res.ms = nowMs() - t0;
}

fn workerShadow(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runShadow(19892, "/tmp/e2e-cp-19892", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFetchHeaders(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFetchHeaders(19893, "/tmp/e2e-cp-19893", case_filter);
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

    if (matchSuite(suite_filter, "dialog_methods")) {
        th1 = std.Thread.spawn(cfg, workerDialog, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "xpath")) {
        th2 = std.Thread.spawn(cfg, workerXpath, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "shadow_dom")) {
        th3 = std.Thread.spawn(cfg, workerShadow, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "fetch_init_headers")) {
        th4 = std.Thread.spawn(cfg, workerFetchHeaders, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH3 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  dialog_methods={any}({d}ms,ran={any}) xpath={any}({d}ms,ran={any}) shadow_dom={any}({d}ms,ran={any}) fetch_init_headers={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
