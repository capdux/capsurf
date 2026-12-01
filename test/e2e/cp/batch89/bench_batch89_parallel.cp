import { nowMs, readVmHwmKb, readCmdline } from "./batch89_helpers";
import { runSuite as runSubtlecryptoGeneratekeyErrors } from "./test_e2e_subtlecrypto_generatekey_errors";
import { runSuite as runSvgAnchorXlinkHref } from "./test_e2e_svg_anchor_xlink_href";
import { runSuite as runSvgCssAttributeValues } from "./test_e2e_svg_css_attribute_values";
import { runSuite as runSvgDashStroke } from "./test_e2e_svg_dash_stroke";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSubtlecryptoGeneratekeyErrors(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSubtlecryptoGeneratekeyErrors(19770, "/tmp/e2e-cp-19770", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgAnchorXlinkHref(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgAnchorXlinkHref(19771, "/tmp/e2e-cp-19771", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgCssAttributeValues(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgCssAttributeValues(19772, "/tmp/e2e-cp-19772", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgDashStroke(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgDashStroke(19773, "/tmp/e2e-cp-19773", case_filter);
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

    if (matchSuite(suite_filter, "subtlecrypto_generatekey_errors")) {
        th1 = std.Thread.spawn(cfg, workerSubtlecryptoGeneratekeyErrors, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_anchor_xlink_href")) {
        th2 = std.Thread.spawn(cfg, workerSvgAnchorXlinkHref, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_css_attribute_values")) {
        th3 = std.Thread.spawn(cfg, workerSvgCssAttributeValues, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_dash_stroke")) {
        th4 = std.Thread.spawn(cfg, workerSvgDashStroke, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH89 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  subtlecrypto_generatekey_errors={any}({d}ms,ran={any}) svg_anchor_xlink_href={any}({d}ms,ran={any}) svg_css_attribute_values={any}({d}ms,ran={any}) svg_dash_stroke={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
