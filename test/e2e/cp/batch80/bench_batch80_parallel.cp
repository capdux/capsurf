import { nowMs, readVmHwmKb, readCmdline } from "./batch80_helpers";
import { runSuite as runInlineStyleFlush } from "./test_e2e_inline_style_flush";
import { runSuite as runInlineSvgVerticalAlign } from "./test_e2e_inline_svg_vertical_align";
import { runSuite as runInlineVisibilityHidden } from "./test_e2e_inline_visibility_hidden";
import { runSuite as runInlineWasmBake } from "./test_e2e_inline_wasm_bake";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerInlineStyleFlush(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineStyleFlush(19734, "/tmp/e2e-cp-19734", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlineSvgVerticalAlign(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineSvgVerticalAlign(19735, "/tmp/e2e-cp-19735", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlineVisibilityHidden(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineVisibilityHidden(19736, "/tmp/e2e-cp-19736", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInlineWasmBake(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInlineWasmBake(19737, "/tmp/e2e-cp-19737", case_filter);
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

    if (matchSuite(suite_filter, "inline_style_flush")) {
        th1 = std.Thread.spawn(cfg, workerInlineStyleFlush, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_svg_vertical_align")) {
        th2 = std.Thread.spawn(cfg, workerInlineSvgVerticalAlign, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_visibility_hidden")) {
        th3 = std.Thread.spawn(cfg, workerInlineVisibilityHidden, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inline_wasm_bake")) {
        th4 = std.Thread.spawn(cfg, workerInlineWasmBake, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH80 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  inline_style_flush={any}({d}ms,ran={any}) inline_svg_vertical_align={any}({d}ms,ran={any}) inline_visibility_hidden={any}({d}ms,ran={any}) inline_wasm_bake={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
