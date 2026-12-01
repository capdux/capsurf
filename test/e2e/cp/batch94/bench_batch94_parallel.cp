import { nowMs, readVmHwmKb, readCmdline } from "./batch94_helpers";
import { runSuite as runViewportDrain } from "./test_e2e_viewport_drain";
import { runSuite as runWasmCrashSurface } from "./test_e2e_wasm_crash_surface";
import { runSuite as runWasmPanicUnwind } from "./test_e2e_wasm_panic_unwind";
import { runSuite as runWebAnimations } from "./test_e2e_web_animations";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerViewportDrain(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runViewportDrain(19790, 20790, "/tmp/e2e-cp-19790", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWasmCrashSurface(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWasmCrashSurface(19791, "/tmp/e2e-cp-19791", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWasmPanicUnwind(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWasmPanicUnwind(19792, "/tmp/e2e-cp-19792", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWebAnimations(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebAnimations(19793, "/tmp/e2e-cp-19793", case_filter);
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

    if (matchSuite(suite_filter, "viewport_drain")) {
        th1 = std.Thread.spawn(cfg, workerViewportDrain, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "wasm_crash_surface")) {
        th2 = std.Thread.spawn(cfg, workerWasmCrashSurface, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "wasm_panic_unwind")) {
        th3 = std.Thread.spawn(cfg, workerWasmPanicUnwind, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "web_animations")) {
        th4 = std.Thread.spawn(cfg, workerWebAnimations, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH94 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  viewport_drain={any}({d}ms,ran={any}) wasm_crash_surface={any}({d}ms,ran={any}) wasm_panic_unwind={any}({d}ms,ran={any}) web_animations={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
