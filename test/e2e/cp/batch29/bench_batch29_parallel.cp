import { nowMs, readVmHwmKb, readCmdline } from "./batch29_helpers";
import { runSuite as runDetachedHandlerIdentity } from "./test_e2e_detached_handler_identity";
import { runSuite as runDetachedNodeReclaim } from "./test_e2e_detached_node_reclaim";
import { runSuite as runDetachedOwnedCaches } from "./test_e2e_detached_owned_caches";
import { runSuite as runDocumentCreatedLegacyMembers } from "./test_e2e_document_created_legacy_members";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerDetachedHandlerIdentity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDetachedHandlerIdentity(19530, "/tmp/e2e-cp-19530", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDetachedNodeReclaim(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDetachedNodeReclaim(19531, "/tmp/e2e-cp-19531", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDetachedOwnedCaches(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDetachedOwnedCaches(19532, "/tmp/e2e-cp-19532", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDocumentCreatedLegacyMembers(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDocumentCreatedLegacyMembers(19533, "/tmp/e2e-cp-19533", case_filter);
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

    if (matchSuite(suite_filter, "detached_handler_identity")) {
        th1 = std.Thread.spawn(cfg, workerDetachedHandlerIdentity, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "detached_node_reclaim")) {
        th2 = std.Thread.spawn(cfg, workerDetachedNodeReclaim, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "detached_owned_caches")) {
        th3 = std.Thread.spawn(cfg, workerDetachedOwnedCaches, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "document_created_legacy_members")) {
        th4 = std.Thread.spawn(cfg, workerDocumentCreatedLegacyMembers, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH29 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  detached_handler_identity={any}({d}ms,ran={any}) detached_node_reclaim={any}({d}ms,ran={any}) detached_owned_caches={any}({d}ms,ran={any}) document_created_legacy_members={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
