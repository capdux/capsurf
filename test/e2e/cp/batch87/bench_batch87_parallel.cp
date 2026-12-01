import { nowMs, readVmHwmKb, readCmdline } from "./batch87_helpers";
import { runSuite as runRequireGlobalShadow } from "./test_e2e_require_global_shadow";
import { runSuite as runResourceTypeNotPageSettable } from "./test_e2e_resource_type_not_page_settable";
import { runSuite as runResponseBodyUnknownId } from "./test_e2e_response_body_unknown_id";
import { runSuite as runRootElementMetrics } from "./test_e2e_root_element_metrics";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerRequireGlobalShadow(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRequireGlobalShadow(19762, "/tmp/e2e-cp-19762", case_filter);
    res.ms = nowMs() - t0;
}

fn workerResourceTypeNotPageSettable(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runResourceTypeNotPageSettable(19763, "/tmp/e2e-cp-19763", case_filter);
    res.ms = nowMs() - t0;
}

fn workerResponseBodyUnknownId(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runResponseBodyUnknownId(19764, "/tmp/e2e-cp-19764", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRootElementMetrics(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRootElementMetrics(19765, "/tmp/e2e-cp-19765", case_filter);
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

    if (matchSuite(suite_filter, "require_global_shadow")) {
        th1 = std.Thread.spawn(cfg, workerRequireGlobalShadow, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "resource_type_not_page_settable")) {
        th2 = std.Thread.spawn(cfg, workerResourceTypeNotPageSettable, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "response_body_unknown_id")) {
        th3 = std.Thread.spawn(cfg, workerResponseBodyUnknownId, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "root_element_metrics")) {
        th4 = std.Thread.spawn(cfg, workerRootElementMetrics, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH87 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  require_global_shadow={any}({d}ms,ran={any}) resource_type_not_page_settable={any}({d}ms,ran={any}) response_body_unknown_id={any}({d}ms,ran={any}) root_element_metrics={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
