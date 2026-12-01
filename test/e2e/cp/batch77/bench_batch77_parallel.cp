import { nowMs, readVmHwmKb, readCmdline } from "./batch77_helpers";
import { runSuite as runCurrentScriptMicrotask } from "./test_e2e_current_script_microtask";
import { runSuite as runDomparserAdoptionHandlePrivacy } from "./test_e2e_domparser_adoption_handle_privacy";
import { runSuite as runDrippingImageBody } from "./test_e2e_dripping_image_body";
import { runSuite as runFloatContainment } from "./test_e2e_float_containment";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCurrentScriptMicrotask(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCurrentScriptMicrotask(19722, "/tmp/e2e-cp-19722", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDomparserAdoptionHandlePrivacy(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDomparserAdoptionHandlePrivacy(19723, "/tmp/e2e-cp-19723", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDrippingImageBody(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDrippingImageBody(19724, "/tmp/e2e-cp-19724", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFloatContainment(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFloatContainment(19725, "/tmp/e2e-cp-19725", case_filter);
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

    if (matchSuite(suite_filter, "current_script_microtask")) {
        th1 = std.Thread.spawn(cfg, workerCurrentScriptMicrotask, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "domparser_adoption_handle_privacy")) {
        th2 = std.Thread.spawn(cfg, workerDomparserAdoptionHandlePrivacy, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "dripping_image_body")) {
        th3 = std.Thread.spawn(cfg, workerDrippingImageBody, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "float_containment")) {
        th4 = std.Thread.spawn(cfg, workerFloatContainment, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH77 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  current_script_microtask={any}({d}ms,ran={any}) domparser_adoption_handle_privacy={any}({d}ms,ran={any}) dripping_image_body={any}({d}ms,ran={any}) float_containment={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
