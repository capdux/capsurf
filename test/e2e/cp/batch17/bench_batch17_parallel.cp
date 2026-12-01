import { nowMs, readVmHwmKb, readCmdline } from "./batch17_helpers";
import { runSuite as runRawTextInnerHtml } from "./test_e2e_raw_text_inner_html";
import { runSuite as runSvgAttributeCase } from "./test_e2e_svg_attribute_case";
import { runSuite as runOptionsCollectionInterface } from "./test_e2e_options_collection_interface";
import { runSuite as runPrefixedAttributeWrites } from "./test_e2e_prefixed_attribute_writes";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerRawTextInnerHtml(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRawTextInnerHtml(19440, "/tmp/e2e-cp-19440", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgAttributeCase(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgAttributeCase(19441, "/tmp/e2e-cp-19441", case_filter);
    res.ms = nowMs() - t0;
}

fn workerOptionsCollectionInterface(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runOptionsCollectionInterface(19442, "/tmp/e2e-cp-19442", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPrefixedAttributeWrites(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPrefixedAttributeWrites(19443, "/tmp/e2e-cp-19443", case_filter);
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

    if (matchSuite(suite_filter, "raw_text_inner_html")) {
        th1 = std.Thread.spawn(cfg, workerRawTextInnerHtml, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_attribute_case")) {
        th2 = std.Thread.spawn(cfg, workerSvgAttributeCase, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "options_collection_interface")) {
        th3 = std.Thread.spawn(cfg, workerOptionsCollectionInterface, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "prefixed_attribute_writes")) {
        th4 = std.Thread.spawn(cfg, workerPrefixedAttributeWrites, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH17 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  raw_text_inner_html={any}({d}ms,ran={any}) svg_attribute_case={any}({d}ms,ran={any}) options_collection_interface={any}({d}ms,ran={any}) prefixed_attribute_writes={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
