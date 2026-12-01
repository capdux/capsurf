import { nowMs, readVmHwmKb, readCmdline } from "./batch53_helpers";
import { runSuite as runParserScriptLifecycle } from "./test_e2e_parser_script_lifecycle";
import { runSuite as runPdfBreakProperties } from "./test_e2e_pdf_break_properties";
import { runSuite as runPdfPageMargins } from "./test_e2e_pdf_page_margins";
import { runSuite as runPercentMarginBasis } from "./test_e2e_percent_margin_basis";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerParserScriptLifecycle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runParserScriptLifecycle(19626, "/tmp/e2e-cp-19626", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPdfBreakProperties(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPdfBreakProperties(19627, "/tmp/e2e-cp-19627", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPdfPageMargins(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPdfPageMargins(19628, "/tmp/e2e-cp-19628", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPercentMarginBasis(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPercentMarginBasis(19629, "/tmp/e2e-cp-19629", case_filter);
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

    if (matchSuite(suite_filter, "parser_script_lifecycle")) {
        th1 = std.Thread.spawn(cfg, workerParserScriptLifecycle, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "pdf_break_properties")) {
        th2 = std.Thread.spawn(cfg, workerPdfBreakProperties, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "pdf_page_margins")) {
        th3 = std.Thread.spawn(cfg, workerPdfPageMargins, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "percent_margin_basis")) {
        th4 = std.Thread.spawn(cfg, workerPercentMarginBasis, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH53 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  parser_script_lifecycle={any}({d}ms,ran={any}) pdf_break_properties={any}({d}ms,ran={any}) pdf_page_margins={any}({d}ms,ran={any}) percent_margin_basis={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
