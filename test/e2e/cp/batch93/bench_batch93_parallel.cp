import { nowMs, readVmHwmKb, readCmdline } from "./batch93_helpers";
import { runSuite as runTerminalSelectionAfterNavigation } from "./test_e2e_terminal_selection_after_navigation";
import { runSuite as runTypedInputValueTracker } from "./test_e2e_typed_input_value_tracker";
import { runSuite as runUnloadCookieOrigin } from "./test_e2e_unload_cookie_origin";
import { runSuite as runVendorPrefixStyle } from "./test_e2e_vendor_prefix_style";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerTerminalSelectionAfterNavigation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTerminalSelectionAfterNavigation(19786, "/tmp/e2e-cp-19786", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTypedInputValueTracker(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTypedInputValueTracker(19787, "/tmp/e2e-cp-19787", case_filter);
    res.ms = nowMs() - t0;
}

fn workerUnloadCookieOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runUnloadCookieOrigin(19788, "/tmp/e2e-cp-19788", case_filter);
    res.ms = nowMs() - t0;
}

fn workerVendorPrefixStyle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runVendorPrefixStyle(19789, "/tmp/e2e-cp-19789", case_filter);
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

    if (matchSuite(suite_filter, "terminal_selection_after_navigation")) {
        th1 = std.Thread.spawn(cfg, workerTerminalSelectionAfterNavigation, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "typed_input_value_tracker")) {
        th2 = std.Thread.spawn(cfg, workerTypedInputValueTracker, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "unload_cookie_origin")) {
        th3 = std.Thread.spawn(cfg, workerUnloadCookieOrigin, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "vendor_prefix_style")) {
        th4 = std.Thread.spawn(cfg, workerVendorPrefixStyle, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH93 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  terminal_selection_after_navigation={any}({d}ms,ran={any}) typed_input_value_tracker={any}({d}ms,ran={any}) unload_cookie_origin={any}({d}ms,ran={any}) vendor_prefix_style={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
