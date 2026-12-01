import { nowMs, readVmHwmKb, readCmdline } from "./batch75_helpers";
import { runSuite as runCssHighlightApi } from "./test_e2e_css_highlight_api";
import { runSuite as runCssIsolateReplies } from "./test_e2e_css_isolate_replies";
import { runSuite as runCssTransitions } from "./test_e2e_css_transitions";
import { runSuite as runClassicComputedImport } from "./test_e2e_classic_computed_import";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCssHighlightApi(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssHighlightApi(19714, "/tmp/e2e-cp-19714", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssIsolateReplies(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssIsolateReplies(19715, "/tmp/e2e-cp-19715", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssTransitions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssTransitions(19716, "/tmp/e2e-cp-19716", case_filter);
    res.ms = nowMs() - t0;
}

fn workerClassicComputedImport(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runClassicComputedImport(19717, "/tmp/e2e-cp-19717", case_filter);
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

    if (matchSuite(suite_filter, "css_highlight_api")) {
        th1 = std.Thread.spawn(cfg, workerCssHighlightApi, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "css_isolate_replies")) {
        th2 = std.Thread.spawn(cfg, workerCssIsolateReplies, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "css_transitions")) {
        th3 = std.Thread.spawn(cfg, workerCssTransitions, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "classic_computed_import")) {
        th4 = std.Thread.spawn(cfg, workerClassicComputedImport, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH75 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  css_highlight_api={any}({d}ms,ran={any}) css_isolate_replies={any}({d}ms,ran={any}) css_transitions={any}({d}ms,ran={any}) classic_computed_import={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
