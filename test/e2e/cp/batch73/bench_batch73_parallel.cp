import { nowMs, readVmHwmKb, readCmdline } from "./batch73_helpers";
import { runSuite as runCornerShapePaint } from "./test_e2e_corner_shape_paint";
import { runSuite as runCorpClassicScript } from "./test_e2e_corp_classic_script";
import { runSuite as runCorsBypassMatrix } from "./test_e2e_cors_bypass_matrix";
import { runSuite as runCorsStylesheets } from "./test_e2e_cors_stylesheets";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCornerShapePaint(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCornerShapePaint(19706, "/tmp/e2e-cp-19706", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCorpClassicScript(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCorpClassicScript(19707, "/tmp/e2e-cp-19707", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCorsBypassMatrix(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCorsBypassMatrix(19708, "/tmp/e2e-cp-19708", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCorsStylesheets(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCorsStylesheets(19709, "/tmp/e2e-cp-19709", case_filter);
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

    if (matchSuite(suite_filter, "corner_shape_paint")) {
        th1 = std.Thread.spawn(cfg, workerCornerShapePaint, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "corp_classic_script")) {
        th2 = std.Thread.spawn(cfg, workerCorpClassicScript, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cors_bypass_matrix")) {
        th3 = std.Thread.spawn(cfg, workerCorsBypassMatrix, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cors_stylesheets")) {
        th4 = std.Thread.spawn(cfg, workerCorsStylesheets, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH73 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  corner_shape_paint={any}({d}ms,ran={any}) corp_classic_script={any}({d}ms,ran={any}) cors_bypass_matrix={any}({d}ms,ran={any}) cors_stylesheets={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
