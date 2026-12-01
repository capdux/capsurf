import { nowMs, readVmHwmKb, readCmdline } from "./batch82_helpers";
import { runSuite as runInsertedScriptCors } from "./test_e2e_inserted_script_cors";
import { runSuite as runInsertedScriptCrossOrigin } from "./test_e2e_inserted_script_cross_origin";
import { runSuite as runInsertedScriptGlobals } from "./test_e2e_inserted_script_globals";
import { runSuite as runInsertedScriptModule } from "./test_e2e_inserted_script_module";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInsertedScriptCors(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptCors(19742, "/tmp/e2e-cp-19742", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsertedScriptCrossOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptCrossOrigin(19743, "/tmp/e2e-cp-19743", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsertedScriptGlobals(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptGlobals(19744, "/tmp/e2e-cp-19744", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInsertedScriptModule(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInsertedScriptModule(19745, "/tmp/e2e-cp-19745", case_filter);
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

    if (matchSuite(suite_filter, "inserted_script_cors")) {
        th1 = std.Thread.spawn(cfg, workerInsertedScriptCors, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inserted_script_cross_origin")) {
        th2 = std.Thread.spawn(cfg, workerInsertedScriptCrossOrigin, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inserted_script_globals")) {
        th3 = std.Thread.spawn(cfg, workerInsertedScriptGlobals, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inserted_script_module")) {
        th4 = std.Thread.spawn(cfg, workerInsertedScriptModule, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH82 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  inserted_script_cors={any}({d}ms,ran={any}) inserted_script_cross_origin={any}({d}ms,ran={any}) inserted_script_globals={any}({d}ms,ran={any}) inserted_script_module={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
