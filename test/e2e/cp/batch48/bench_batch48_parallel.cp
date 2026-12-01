import { nowMs, readVmHwmKb, readCmdline } from "./batch48_helpers";
import { runSuite as runModuleQueryVariant } from "./test_e2e_module_query_variant";
import { runSuite as runModuleRegistry } from "./test_e2e_module_registry";
import { runSuite as runMousedownFocusDefaultAction } from "./test_e2e_mousedown_focus_default_action";
import { runSuite as runMouseInputFields } from "./test_e2e_mouse_input_fields";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerModuleQueryVariant(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runModuleQueryVariant(19606, "/tmp/e2e-cp-19606", case_filter);
    res.ms = nowMs() - t0;
}

fn workerModuleRegistry(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runModuleRegistry(19607, "/tmp/e2e-cp-19607", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMousedownFocusDefaultAction(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMousedownFocusDefaultAction(19608, "/tmp/e2e-cp-19608", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMouseInputFields(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMouseInputFields(19609, "/tmp/e2e-cp-19609", case_filter);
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

    if (matchSuite(suite_filter, "module_query_variant")) {
        th1 = std.Thread.spawn(cfg, workerModuleQueryVariant, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "module_registry")) {
        th2 = std.Thread.spawn(cfg, workerModuleRegistry, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "mousedown_focus_default_action")) {
        th3 = std.Thread.spawn(cfg, workerMousedownFocusDefaultAction, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "mouse_input_fields")) {
        th4 = std.Thread.spawn(cfg, workerMouseInputFields, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH48 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  module_query_variant={any}({d}ms,ran={any}) module_registry={any}({d}ms,ran={any}) mousedown_focus_default_action={any}({d}ms,ran={any}) mouse_input_fields={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
