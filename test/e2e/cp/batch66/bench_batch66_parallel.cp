import { nowMs, readVmHwmKb, readCmdline } from "./batch66_helpers";
import { runSuite as runTrustedFetchMetadata } from "./test_e2e_trusted_fetch_metadata";
import { runSuite as runTtyNavParamsPageInitiated } from "./test_e2e_tty_nav_params_page_initiated";
import { runSuite as runTtyTodomvcControls } from "./test_e2e_tty_todomvc_controls";
import { runSuite as runTtyWheelGrid } from "./test_e2e_tty_wheel_grid";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerTrustedFetchMetadata(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTrustedFetchMetadata(19678, "/tmp/e2e-cp-19678", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTtyNavParamsPageInitiated(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTtyNavParamsPageInitiated(19679, "/tmp/e2e-cp-19679", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTtyTodomvcControls(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTtyTodomvcControls(19680, "/tmp/e2e-cp-19680", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTtyWheelGrid(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTtyWheelGrid(19681, "/tmp/e2e-cp-19681", case_filter);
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

    if (matchSuite(suite_filter, "trusted_fetch_metadata")) {
        th1 = std.Thread.spawn(cfg, workerTrustedFetchMetadata, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "tty_nav_params_page_initiated")) {
        th2 = std.Thread.spawn(cfg, workerTtyNavParamsPageInitiated, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "tty_todomvc_controls")) {
        th3 = std.Thread.spawn(cfg, workerTtyTodomvcControls, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "tty_wheel_grid")) {
        th4 = std.Thread.spawn(cfg, workerTtyWheelGrid, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH66 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  trusted_fetch_metadata={any}({d}ms,ran={any}) tty_nav_params_page_initiated={any}({d}ms,ran={any}) tty_todomvc_controls={any}({d}ms,ran={any}) tty_wheel_grid={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
