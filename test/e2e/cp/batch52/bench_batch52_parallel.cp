import { nowMs, readVmHwmKb, readCmdline } from "./batch52_helpers";
import { runSuite as runPageFrameMetadata } from "./test_e2e_page_frame_metadata";
import { runSuite as runPageGetLayoutMetrics } from "./test_e2e_page_get_layout_metrics";
import { runSuite as runPageModuleRegistry } from "./test_e2e_page_module_registry";
import { runSuite as runPageWrappedCreateElement } from "./test_e2e_page_wrapped_create_element";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerPageFrameMetadata(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPageFrameMetadata(19622, "/tmp/e2e-cp-19622", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPageGetLayoutMetrics(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPageGetLayoutMetrics(19623, "/tmp/e2e-cp-19623", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPageModuleRegistry(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPageModuleRegistry(19624, "/tmp/e2e-cp-19624", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPageWrappedCreateElement(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPageWrappedCreateElement(19625, "/tmp/e2e-cp-19625", case_filter);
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

    if (matchSuite(suite_filter, "page_frame_metadata")) {
        th1 = std.Thread.spawn(cfg, workerPageFrameMetadata, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "page_get_layout_metrics")) {
        th2 = std.Thread.spawn(cfg, workerPageGetLayoutMetrics, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "page_module_registry")) {
        th3 = std.Thread.spawn(cfg, workerPageModuleRegistry, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "page_wrapped_create_element")) {
        th4 = std.Thread.spawn(cfg, workerPageWrappedCreateElement, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH52 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  page_frame_metadata={any}({d}ms,ran={any}) page_get_layout_metrics={any}({d}ms,ran={any}) page_module_registry={any}({d}ms,ran={any}) page_wrapped_create_element={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
