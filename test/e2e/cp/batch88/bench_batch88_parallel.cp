import { nowMs, readVmHwmKb, readCmdline } from "./batch88_helpers";
import { runSuite as runRuntimeGetHeapUsage } from "./test_e2e_runtime_get_heap_usage";
import { runSuite as runRuntimeRemoteObjectClassname } from "./test_e2e_runtime_remote_object_classname";
import { runSuite as runRuntimeWaitForSelector } from "./test_e2e_runtime_wait_for_selector";
import { runSuite as runStyloLayoutMiscValues } from "./test_e2e_stylo_layout_misc_values";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerRuntimeGetHeapUsage(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRuntimeGetHeapUsage(19766, "/tmp/e2e-cp-19766", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRuntimeRemoteObjectClassname(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRuntimeRemoteObjectClassname(19767, "/tmp/e2e-cp-19767", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRuntimeWaitForSelector(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRuntimeWaitForSelector(19768, "/tmp/e2e-cp-19768", case_filter);
    res.ms = nowMs() - t0;
}

fn workerStyloLayoutMiscValues(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStyloLayoutMiscValues(19769, "/tmp/e2e-cp-19769", case_filter);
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

    if (matchSuite(suite_filter, "runtime_get_heap_usage")) {
        th1 = std.Thread.spawn(cfg, workerRuntimeGetHeapUsage, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "runtime_remote_object_classname")) {
        th2 = std.Thread.spawn(cfg, workerRuntimeRemoteObjectClassname, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "runtime_wait_for_selector")) {
        th3 = std.Thread.spawn(cfg, workerRuntimeWaitForSelector, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "stylo_layout_misc_values")) {
        th4 = std.Thread.spawn(cfg, workerStyloLayoutMiscValues, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH88 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  runtime_get_heap_usage={any}({d}ms,ran={any}) runtime_remote_object_classname={any}({d}ms,ran={any}) runtime_wait_for_selector={any}({d}ms,ran={any}) stylo_layout_misc_values={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
