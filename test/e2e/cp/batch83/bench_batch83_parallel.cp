import { nowMs, readVmHwmKb, readCmdline } from "./batch83_helpers";
import { runSuite as runInsertedScript } from "./test_e2e_inserted_script";
import { runSuite as runInsetBoxShadow } from "./test_e2e_inset_box_shadow";
import { runSuite as runInterceptionAbandonedPark } from "./test_e2e_interception_abandoned_park";
import { runSuite as runInterfaceOwnProperties } from "./test_e2e_interface_own_properties";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInsertedScript(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScript(19746, 20746, "/tmp/e2e-cp-19746", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsetBoxShadow(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsetBoxShadow(19747, "/tmp/e2e-cp-19747", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInterceptionAbandonedPark(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInterceptionAbandonedPark(19748, "/tmp/e2e-cp-19748", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInterfaceOwnProperties(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInterfaceOwnProperties(19749, "/tmp/e2e-cp-19749", case_filter);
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

    if (matchSuite(suite_filter, "inserted_script")) {
        th1 = std.Thread.spawn(cfg, workerInsertedScript, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inset_box_shadow")) {
        th2 = std.Thread.spawn(cfg, workerInsetBoxShadow, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "interception_abandoned_park")) {
        th3 = std.Thread.spawn(cfg, workerInterceptionAbandonedPark, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "interface_own_properties")) {
        th4 = std.Thread.spawn(cfg, workerInterfaceOwnProperties, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH83 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  inserted_script={any}({d}ms,ran={any}) inset_box_shadow={any}({d}ms,ran={any}) interception_abandoned_park={any}({d}ms,ran={any}) interface_own_properties={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
