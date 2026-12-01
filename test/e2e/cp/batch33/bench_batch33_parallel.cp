import { nowMs, readVmHwmKb, readCmdline } from "./batch33_helpers";
import { runSuite as runFetchInterception } from "./test_e2e_fetch_interception";
import { runSuite as runFetchSlotOrder } from "./test_e2e_fetch_slot_order";
import { runSuite as runFileReaderEventTasks } from "./test_e2e_filereader_event_tasks";
import { runSuite as runFixedPositionScroll } from "./test_e2e_fixed_position_scroll";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerFetchInterception(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFetchInterception(19546, "/tmp/e2e-cp-19546", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFetchSlotOrder(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFetchSlotOrder(19547, "/tmp/e2e-cp-19547", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFileReaderEventTasks(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFileReaderEventTasks(19548, "/tmp/e2e-cp-19548", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFixedPositionScroll(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFixedPositionScroll(19549, "/tmp/e2e-cp-19549", case_filter);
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

    if (matchSuite(suite_filter, "fetch_interception")) {
        th1 = std.Thread.spawn(cfg, workerFetchInterception, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "fetch_slot_order")) {
        th2 = std.Thread.spawn(cfg, workerFetchSlotOrder, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "filereader_event_tasks")) {
        th3 = std.Thread.spawn(cfg, workerFileReaderEventTasks, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "fixed_position_scroll")) {
        th4 = std.Thread.spawn(cfg, workerFixedPositionScroll, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH33 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  fetch_interception={any}({d}ms,ran={any}) fetch_slot_order={any}({d}ms,ran={any}) filereader_event_tasks={any}({d}ms,ran={any}) fixed_position_scroll={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
