import { nowMs, readVmHwmKb, readCmdline } from "./batch63_helpers";
import { runSuite as runStickyPosition } from "./test_e2e_sticky_position";
import { runSuite as runStyleChurnMemory } from "./test_e2e_style_churn_memory";
import { runSuite as runTextContentMemory } from "./test_e2e_text_content_memory";
import { runSuite as runTextFillColor } from "./test_e2e_text_fill_color";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerStickyPosition(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStickyPosition(19666, "/tmp/e2e-cp-19666", case_filter);
    res.ms = nowMs() - t0;
}

fn workerStyleChurnMemory(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStyleChurnMemory(19667, "/tmp/e2e-cp-19667", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTextContentMemory(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTextContentMemory(19668, "/tmp/e2e-cp-19668", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTextFillColor(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTextFillColor(19669, "/tmp/e2e-cp-19669", case_filter);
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

    if (matchSuite(suite_filter, "sticky_position")) {
        th1 = std.Thread.spawn(cfg, workerStickyPosition, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "style_churn_memory")) {
        th2 = std.Thread.spawn(cfg, workerStyleChurnMemory, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "text_content_memory")) {
        th3 = std.Thread.spawn(cfg, workerTextContentMemory, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "text_fill_color")) {
        th4 = std.Thread.spawn(cfg, workerTextFillColor, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH63 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  sticky_position={any}({d}ms,ran={any}) style_churn_memory={any}({d}ms,ran={any}) text_content_memory={any}({d}ms,ran={any}) text_fill_color={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
