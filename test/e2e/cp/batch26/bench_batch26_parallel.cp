import { nowMs, readVmHwmKb, readCmdline } from "./batch26_helpers";
import { runSuite as runCanvasNaturalSize } from "./test_e2e_canvas_natural_size";
import { runSuite as runCanvasRawRenderer } from "./test_e2e_canvas_raw_renderer";
import { runSuite as runCanvasTextUpgrade } from "./test_e2e_canvas_text_upgrade";
import { runSuite as runCaretAfterTyping } from "./test_e2e_caret_after_typing";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCanvasNaturalSize(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasNaturalSize(19518, "/tmp/e2e-cp-19518", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCanvasRawRenderer(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasRawRenderer(19519, "/tmp/e2e-cp-19519", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCanvasTextUpgrade(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasTextUpgrade(19520, "/tmp/e2e-cp-19520", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCaretAfterTyping(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCaretAfterTyping(19521, "/tmp/e2e-cp-19521", case_filter);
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

    if (matchSuite(suite_filter, "canvas_natural_size")) {
        th1 = std.Thread.spawn(cfg, workerCanvasNaturalSize, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "canvas_raw_renderer")) {
        th2 = std.Thread.spawn(cfg, workerCanvasRawRenderer, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "canvas_text_upgrade")) {
        th3 = std.Thread.spawn(cfg, workerCanvasTextUpgrade, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "caret_after_typing")) {
        th4 = std.Thread.spawn(cfg, workerCaretAfterTyping, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH26 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  canvas_natural_size={any}({d}ms,ran={any}) canvas_raw_renderer={any}({d}ms,ran={any}) canvas_text_upgrade={any}({d}ms,ran={any}) caret_after_typing={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
