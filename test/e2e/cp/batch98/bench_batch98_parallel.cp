import { nowMs, readVmHwmKb, readCmdline } from "./batch98_helpers";
import { runSuite as runBridgeProxyStackLimit } from "./test_e2e_bridge_proxy_stack_limit";
import { runSuite as runBridgeV8DefinesOnBoa } from "./test_e2e_bridge_v8_defines_on_boa";
import { runSuite as runBoaDeepNesting } from "./test_e2e_boa_deep_nesting";
import { runSuite as runBoaErrorStack } from "./test_e2e_boa_error_stack";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerBridgeProxyStackLimit(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeProxyStackLimit(19806, "/tmp/e2e-cp-19806", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeV8DefinesOnBoa(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeV8DefinesOnBoa(19807, "/tmp/e2e-cp-19807", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBoaDeepNesting(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBoaDeepNesting(19808, "/tmp/e2e-cp-19808", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBoaErrorStack(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBoaErrorStack(19809, "/tmp/e2e-cp-19809", case_filter);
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

    if (matchSuite(suite_filter, "bridge_proxy_stack_limit")) {
        th1 = std.Thread.spawn(cfg, workerBridgeProxyStackLimit, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_v8_defines_on_boa")) {
        th2 = std.Thread.spawn(cfg, workerBridgeV8DefinesOnBoa, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "boa_deep_nesting")) {
        th3 = std.Thread.spawn(cfg, workerBoaDeepNesting, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "boa_error_stack")) {
        th4 = std.Thread.spawn(cfg, workerBoaErrorStack, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH98 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  bridge_proxy_stack_limit={any}({d}ms,ran={any}) bridge_v8_defines_on_boa={any}({d}ms,ran={any}) boa_deep_nesting={any}({d}ms,ran={any}) boa_error_stack={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
