import { nowMs, readVmHwmKb, readCmdline } from "./batch43_helpers";
import { runSuite as runLandingPage } from "./test_e2e_landing_page";
import { runSuite as runLargeScriptBundles } from "./test_e2e_large_script_bundles";
import { runSuite as runLateTimerImageLoad } from "./test_e2e_late_timer_image_load";
import { runSuite as runLayerBudget } from "./test_e2e_layer_budget";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerLandingPage(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLandingPage(19586, "/tmp/e2e-cp-19586", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLargeScriptBundles(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLargeScriptBundles(19587, "/tmp/e2e-cp-19587", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLateTimerImageLoad(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLateTimerImageLoad(19588, "/tmp/e2e-cp-19588", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLayerBudget(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLayerBudget(19589, "/tmp/e2e-cp-19589", case_filter);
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

    if (matchSuite(suite_filter, "landing_page")) {
        th1 = std.Thread.spawn(cfg, workerLandingPage, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "large_script_bundles")) {
        th2 = std.Thread.spawn(cfg, workerLargeScriptBundles, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "late_timer_image_load")) {
        th3 = std.Thread.spawn(cfg, workerLateTimerImageLoad, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "layer_budget")) {
        th4 = std.Thread.spawn(cfg, workerLayerBudget, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH43 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  landing_page={any}({d}ms,ran={any}) large_script_bundles={any}({d}ms,ran={any}) late_timer_image_load={any}({d}ms,ran={any}) layer_budget={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
