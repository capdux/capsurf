import { nowMs, readVmHwmKb, readCmdline } from "./batch28_helpers";
import { runSuite as runCdpScrollIntoView } from "./test_e2e_cdp_scroll_into_view";
import { runSuite as runCdpUpgradeOrigin } from "./test_e2e_cdp_upgrade_origin";
import { runSuite as runDataTransferItemsAdd } from "./test_e2e_data_transfer_items_add";
import { runSuite as runDedicatedWorker } from "./test_e2e_dedicated_worker";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCdpScrollIntoView(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCdpScrollIntoView(19526, "/tmp/e2e-cp-19526", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCdpUpgradeOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCdpUpgradeOrigin(19527, "/tmp/e2e-cp-19527", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDataTransferItemsAdd(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDataTransferItemsAdd(19528, "/tmp/e2e-cp-19528", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDedicatedWorker(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDedicatedWorker(19529, "/tmp/e2e-cp-19529", case_filter);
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

    if (matchSuite(suite_filter, "cdp_scroll_into_view")) {
        th1 = std.Thread.spawn(cfg, workerCdpScrollIntoView, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cdp_upgrade_origin")) {
        th2 = std.Thread.spawn(cfg, workerCdpUpgradeOrigin, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "data_transfer_items_add")) {
        th3 = std.Thread.spawn(cfg, workerDataTransferItemsAdd, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "dedicated_worker")) {
        th4 = std.Thread.spawn(cfg, workerDedicatedWorker, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH28 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  cdp_scroll_into_view={any}({d}ms,ran={any}) cdp_upgrade_origin={any}({d}ms,ran={any}) data_transfer_items_add={any}({d}ms,ran={any}) dedicated_worker={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
