import { nowMs, readVmHwmKb, readCmdline } from "./batch15_helpers";
import { runSuite as runComputedStyleReads } from "./test_e2e_computed_style_reads";
import { runSuite as runInnerTextGetter } from "./test_e2e_inner_text_getter";
import { runSuite as runEventOwnProperties } from "./test_e2e_event_own_properties";
import { runSuite as runCustomElementImportNode } from "./test_e2e_custom_element_import_node";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerComputedStyleReads(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runComputedStyleReads(19420, "/tmp/e2e-cp-19420", case_filter);
    res.ms = nowMs() - t0;
}

fn workerInnerTextGetter(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runInnerTextGetter(19421, "/tmp/e2e-cp-19421", case_filter);
    res.ms = nowMs() - t0;
}

fn workerEventOwnProperties(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runEventOwnProperties(19422, "/tmp/e2e-cp-19422", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCustomElementImportNode(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCustomElementImportNode(19423, "/tmp/e2e-cp-19423", case_filter);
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

    if (matchSuite(suite_filter, "computed_style_reads")) {
        th1 = std.Thread.spawn(cfg, workerComputedStyleReads, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "inner_text_getter")) {
        th2 = std.Thread.spawn(cfg, workerInnerTextGetter, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "event_own_properties")) {
        th3 = std.Thread.spawn(cfg, workerEventOwnProperties, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "custom_element_import_node")) {
        th4 = std.Thread.spawn(cfg, workerCustomElementImportNode, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH15 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  computed_style_reads={any}({d}ms,ran={any}) inner_text_getter={any}({d}ms,ran={any}) event_own_properties={any}({d}ms,ran={any}) custom_element_import_node={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
