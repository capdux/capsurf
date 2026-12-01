import { nowMs, readVmHwmKb, readCmdline } from "./batch92_helpers";
import { runSuite as runTableCaptionSizing } from "./test_e2e_table_caption_sizing";
import { runSuite as runTableCollapsedBorderSpans } from "./test_e2e_table_collapsed_border_spans";
import { runSuite as runTabsTabStops } from "./test_e2e_tabs_tab_stops";
import { runSuite as runTargetDomReclaim } from "./test_e2e_target_dom_reclaim";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerTableCaptionSizing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTableCaptionSizing(19782, "/tmp/e2e-cp-19782", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTableCollapsedBorderSpans(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTableCollapsedBorderSpans(19783, "/tmp/e2e-cp-19783", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTabsTabStops(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTabsTabStops(19784, "/tmp/e2e-cp-19784", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTargetDomReclaim(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTargetDomReclaim(19785, 20785, "/tmp/e2e-cp-19785", case_filter);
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

    if (matchSuite(suite_filter, "table_caption_sizing")) {
        th1 = std.Thread.spawn(cfg, workerTableCaptionSizing, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "table_collapsed_border_spans")) {
        th2 = std.Thread.spawn(cfg, workerTableCollapsedBorderSpans, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "tabs_tab_stops")) {
        th3 = std.Thread.spawn(cfg, workerTabsTabStops, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "target_dom_reclaim")) {
        th4 = std.Thread.spawn(cfg, workerTargetDomReclaim, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH92 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  table_caption_sizing={any}({d}ms,ran={any}) table_collapsed_border_spans={any}({d}ms,ran={any}) tabs_tab_stops={any}({d}ms,ran={any}) target_dom_reclaim={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
