import { nowMs, readVmHwmKb, readCmdline } from "./batch5_helpers";
import { runSuite as runMutation } from "./test_e2e_mutation_observer";
import { runSuite as runRange } from "./test_e2e_range_contextual_fragment";
import { runSuite as runEventTarget } from "./test_e2e_event_target_listeners";
import { runSuite as runFormControls } from "./test_e2e_form_controls_named_item";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerMutation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMutation(19910, "/tmp/e2e-cp-19910", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRange(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRange(19911, "/tmp/e2e-cp-19911", case_filter);
    res.ms = nowMs() - t0;
}

fn workerEventTarget(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEventTarget(19912, "/tmp/e2e-cp-19912", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFormControls(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFormControls(19913, "/tmp/e2e-cp-19913", case_filter);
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

    if (matchSuite(suite_filter, "mutation_observer")) {
        th1 = std.Thread.spawn(cfg, workerMutation, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "range_contextual_fragment")) {
        th2 = std.Thread.spawn(cfg, workerRange, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "event_target_listeners")) {
        th3 = std.Thread.spawn(cfg, workerEventTarget, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "form_controls_named_item")) {
        th4 = std.Thread.spawn(cfg, workerFormControls, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH5 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  mutation_observer={any}({d}ms,ran={any}) range_contextual_fragment={any}({d}ms,ran={any}) event_target_listeners={any}({d}ms,ran={any}) form_controls_named_item={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
