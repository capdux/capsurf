import { nowMs, readVmHwmKb, readCmdline } from "./batch6_helpers";
import { runSuite as runComputedCustomProp } from "./test_e2e_computed_custom_property";
import { runSuite as runDomParserDataset } from "./test_e2e_dom_parser_dataset";
import { runSuite as runTemplateContentParse } from "./test_e2e_template_content_parse";
import { runSuite as runSvgShapeClientRect } from "./test_e2e_svg_shape_client_rect";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerComputedCustomProp(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runComputedCustomProp(19930, "/tmp/e2e-cp-19930", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDomParserDataset(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDomParserDataset(19931, "/tmp/e2e-cp-19931", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTemplateContentParse(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTemplateContentParse(19932, "/tmp/e2e-cp-19932", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgShapeClientRect(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgShapeClientRect(19933, "/tmp/e2e-cp-19933", case_filter);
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

    if (matchSuite(suite_filter, "computed_custom_property")) {
        th1 = std.Thread.spawn(cfg, workerComputedCustomProp, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "dom_parser_dataset")) {
        th2 = std.Thread.spawn(cfg, workerDomParserDataset, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "template_content_parse")) {
        th3 = std.Thread.spawn(cfg, workerTemplateContentParse, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_shape_client_rect")) {
        th4 = std.Thread.spawn(cfg, workerSvgShapeClientRect, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH6 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  computed_custom_property={any}({d}ms,ran={any}) dom_parser_dataset={any}({d}ms,ran={any}) template_content_parse={any}({d}ms,ran={any}) svg_shape_client_rect={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
