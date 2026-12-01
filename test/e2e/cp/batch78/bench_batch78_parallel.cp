import { nowMs, readVmHwmKb, readCmdline } from "./batch78_helpers";
import { runSuite as runFloatLayoutRegressions } from "./test_e2e_float_layout_regressions";
import { runSuite as runFloatingPopup } from "./test_e2e_floating_popup";
import { runSuite as runFontFaceUnicodeRangeGating } from "./test_e2e_font_face_unicode_range_gating";
import { runSuite as runForbiddenRequestHeaders } from "./test_e2e_forbidden_request_headers";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerFloatLayoutRegressions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFloatLayoutRegressions(19726, "/tmp/e2e-cp-19726", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFloatingPopup(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFloatingPopup(19727, "/tmp/e2e-cp-19727", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFontFaceUnicodeRangeGating(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFontFaceUnicodeRangeGating(19728, "/tmp/e2e-cp-19728", case_filter);
    res.ms = nowMs() - t0;
}

fn workerForbiddenRequestHeaders(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runForbiddenRequestHeaders(19729, "/tmp/e2e-cp-19729", case_filter);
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

    if (matchSuite(suite_filter, "float_layout_regressions")) {
        th1 = std.Thread.spawn(cfg, workerFloatLayoutRegressions, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "floating_popup")) {
        th2 = std.Thread.spawn(cfg, workerFloatingPopup, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "font_face_unicode_range_gating")) {
        th3 = std.Thread.spawn(cfg, workerFontFaceUnicodeRangeGating, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "forbidden_request_headers")) {
        th4 = std.Thread.spawn(cfg, workerForbiddenRequestHeaders, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH78 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  float_layout_regressions={any}({d}ms,ran={any}) floating_popup={any}({d}ms,ran={any}) font_face_unicode_range_gating={any}({d}ms,ran={any}) forbidden_request_headers={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
