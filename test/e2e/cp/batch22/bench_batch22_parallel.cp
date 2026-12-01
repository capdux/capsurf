import { nowMs, readVmHwmKb, readCmdline } from "./batch22_helpers";
import { runSuite as runAwaitedEvalNoDeadline } from "./test_e2e_awaited_eval_no_deadline";
import { runSuite as runBackgroundReopenLifecycle } from "./test_e2e_background_reopen_lifecycle";
import { runSuite as runBgImageCapture } from "./test_e2e_bg_image_capture";
import { runSuite as runBlankPageFetch } from "./test_e2e_blank_page_fetch";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAwaitedEvalNoDeadline(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAwaitedEvalNoDeadline(19472, "/tmp/e2e-cp-19472", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBackgroundReopenLifecycle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBackgroundReopenLifecycle(19473, "/tmp/e2e-cp-19473", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBgImageCapture(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBgImageCapture(19474, "/tmp/e2e-cp-19474", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBlankPageFetch(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBlankPageFetch(19475, "/tmp/e2e-cp-19475", case_filter);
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

    if (matchSuite(suite_filter, "awaited_eval_no_deadline")) {
        th1 = std.Thread.spawn(cfg, workerAwaitedEvalNoDeadline, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "background_reopen_lifecycle")) {
        th2 = std.Thread.spawn(cfg, workerBackgroundReopenLifecycle, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bg_image_capture")) {
        th3 = std.Thread.spawn(cfg, workerBgImageCapture, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "blank_page_fetch")) {
        th4 = std.Thread.spawn(cfg, workerBlankPageFetch, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH22 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  awaited_eval_no_deadline={any}({d}ms,ran={any}) background_reopen_lifecycle={any}({d}ms,ran={any}) bg_image_capture={any}({d}ms,ran={any}) blank_page_fetch={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
