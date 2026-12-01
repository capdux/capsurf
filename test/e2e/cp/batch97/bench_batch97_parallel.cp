import { nowMs, readVmHwmKb, readCmdline } from "./batch97_helpers";
import { runSuite as runBridgeHealAtEntry } from "./test_e2e_bridge_heal_at_entry";
import { runSuite as runBridgeInheritV8 } from "./test_e2e_bridge_inherit_v8";
import { runSuite as runBridgePinIdentity } from "./test_e2e_bridge_pin_identity";
import { runSuite as runBridgePinStats } from "./test_e2e_bridge_pin_stats";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerBridgeHealAtEntry(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeHealAtEntry(19802, "/tmp/e2e-cp-19802", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeInheritV8(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeInheritV8(19803, "/tmp/e2e-cp-19803", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgePinIdentity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgePinIdentity(19804, "/tmp/e2e-cp-19804", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgePinStats(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgePinStats(19805, "/tmp/e2e-cp-19805", case_filter);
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

    if (matchSuite(suite_filter, "bridge_heal_at_entry")) {
        th1 = std.Thread.spawn(cfg, workerBridgeHealAtEntry, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_inherit_v8")) {
        th2 = std.Thread.spawn(cfg, workerBridgeInheritV8, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_pin_identity")) {
        th3 = std.Thread.spawn(cfg, workerBridgePinIdentity, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_pin_stats")) {
        th4 = std.Thread.spawn(cfg, workerBridgePinStats, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH97 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  bridge_heal_at_entry={any}({d}ms,ran={any}) bridge_inherit_v8={any}({d}ms,ran={any}) bridge_pin_identity={any}({d}ms,ran={any}) bridge_pin_stats={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
