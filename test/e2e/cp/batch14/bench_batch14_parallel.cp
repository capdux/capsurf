import { nowMs, readVmHwmKb, readCmdline } from "./batch14_helpers";
import { runSuite as runWindowConstructors } from "./test_e2e_window_constructors";
import { runSuite as runStaticNodeListItem } from "./test_e2e_static_node_list_item";
import { runSuite as runStaleNodeMatches } from "./test_e2e_stale_node_matches";
import { runSuite as runClassicRegexGlobals } from "./test_e2e_classic_regex_globals";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerWindowConstructors(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWindowConstructors(19410, "/tmp/e2e-cp-19410", case_filter);
    res.ms = nowMs() - t0;
}

fn workerStaticNodeListItem(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStaticNodeListItem(19411, "/tmp/e2e-cp-19411", case_filter);
    res.ms = nowMs() - t0;
}

fn workerStaleNodeMatches(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStaleNodeMatches(19412, "/tmp/e2e-cp-19412", case_filter);
    res.ms = nowMs() - t0;
}

fn workerClassicRegexGlobals(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runClassicRegexGlobals(19413, "/tmp/e2e-cp-19413", case_filter);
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

    if (matchSuite(suite_filter, "window_constructors")) {
        th1 = std.Thread.spawn(cfg, workerWindowConstructors, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "static_node_list_item")) {
        th2 = std.Thread.spawn(cfg, workerStaticNodeListItem, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "stale_node_matches")) {
        th3 = std.Thread.spawn(cfg, workerStaleNodeMatches, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "classic_regex_globals")) {
        th4 = std.Thread.spawn(cfg, workerClassicRegexGlobals, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH14 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  window_constructors={any}({d}ms,ran={any}) static_node_list_item={any}({d}ms,ran={any}) stale_node_matches={any}({d}ms,ran={any}) classic_regex_globals={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
