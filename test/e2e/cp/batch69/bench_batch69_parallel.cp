import { nowMs, readVmHwmKb, readCmdline } from "./batch69_helpers";
import { runSuite as runWindowPageFunctions } from "./test_e2e_window_page_functions";
import { runSuite as runWptRegressionDebt } from "./test_e2e_wpt_regression_debt";
import { runSuite as runWritingSuggestions } from "./test_e2e_writing_suggestions";
import { runSuite as runWrittenScriptOrder } from "./test_e2e_written_script_order";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerWindowPageFunctions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWindowPageFunctions(19690, "/tmp/e2e-cp-19690", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWptRegressionDebt(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWptRegressionDebt(19691, "/tmp/e2e-cp-19691", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWritingSuggestions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWritingSuggestions(19692, "/tmp/e2e-cp-19692", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWrittenScriptOrder(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWrittenScriptOrder(19693, "/tmp/e2e-cp-19693", case_filter);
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

    if (matchSuite(suite_filter, "window_page_functions")) {
        th1 = std.Thread.spawn(cfg, workerWindowPageFunctions, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "wpt_regression_debt")) {
        th2 = std.Thread.spawn(cfg, workerWptRegressionDebt, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "writing_suggestions")) {
        th3 = std.Thread.spawn(cfg, workerWritingSuggestions, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "written_script_order")) {
        th4 = std.Thread.spawn(cfg, workerWrittenScriptOrder, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH69 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  window_page_functions={any}({d}ms,ran={any}) wpt_regression_debt={any}({d}ms,ran={any}) writing_suggestions={any}({d}ms,ran={any}) written_script_order={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
