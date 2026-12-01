import { nowMs, readVmHwmKb, readCmdline } from "./batch85_helpers";
import { runSuite as runIsolateWallCap } from "./test_e2e_isolate_wall_cap";
import { runSuite as runMutationObserverCreatedDocument } from "./test_e2e_mutation_observer_created_document";
import { runSuite as runNamedGlobalLive } from "./test_e2e_named_global_live";
import { runSuite as runNativeFunctionShape } from "./test_e2e_native_function_shape";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerIsolateWallCap(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIsolateWallCap(19754, "/tmp/e2e-cp-19754", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMutationObserverCreatedDocument(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMutationObserverCreatedDocument(19755, "/tmp/e2e-cp-19755", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNamedGlobalLive(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNamedGlobalLive(19756, "/tmp/e2e-cp-19756", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNativeFunctionShape(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNativeFunctionShape(19757, "/tmp/e2e-cp-19757", case_filter);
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

    if (matchSuite(suite_filter, "isolate_wall_cap")) {
        th1 = std.Thread.spawn(cfg, workerIsolateWallCap, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "mutation_observer_created_document")) {
        th2 = std.Thread.spawn(cfg, workerMutationObserverCreatedDocument, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "named_global_live")) {
        th3 = std.Thread.spawn(cfg, workerNamedGlobalLive, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "native_function_shape")) {
        th4 = std.Thread.spawn(cfg, workerNativeFunctionShape, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH85 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  isolate_wall_cap={any}({d}ms,ran={any}) mutation_observer_created_document={any}({d}ms,ran={any}) named_global_live={any}({d}ms,ran={any}) native_function_shape={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
