import { nowMs, readVmHwmKb, readCmdline } from "./batch12_helpers";
import { runSuite as runStyleDeclarationObjectMembers } from "./test_e2e_style_declaration_object_members";
import { runSuite as runComputedTransformMatrix } from "./test_e2e_computed_transform_matrix";
import { runSuite as runCustomElementAttributes } from "./test_e2e_custom_element_attributes";
import { runSuite as runDocumentTitleSvg } from "./test_e2e_document_title_svg";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerStyleDeclarationObjectMembers(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runStyleDeclarationObjectMembers(19990, "/tmp/e2e-cp-19990", case_filter);
    res.ms = nowMs() - t0;
}

fn workerComputedTransformMatrix(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runComputedTransformMatrix(19991, "/tmp/e2e-cp-19991", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCustomElementAttributes(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCustomElementAttributes(19992, "/tmp/e2e-cp-19992", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDocumentTitleSvg(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDocumentTitleSvg(19993, "/tmp/e2e-cp-19993", case_filter);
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

    if (matchSuite(suite_filter, "style_declaration_object_members")) {
        th1 = std.Thread.spawn(cfg, workerStyleDeclarationObjectMembers, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "computed_transform_matrix")) {
        th2 = std.Thread.spawn(cfg, workerComputedTransformMatrix, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "custom_element_attributes")) {
        th3 = std.Thread.spawn(cfg, workerCustomElementAttributes, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "document_title_svg")) {
        th4 = std.Thread.spawn(cfg, workerDocumentTitleSvg, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH12 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  style_declaration_object_members={any}({d}ms,ran={any}) computed_transform_matrix={any}({d}ms,ran={any}) custom_element_attributes={any}({d}ms,ran={any}) document_title_svg={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
