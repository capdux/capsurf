import { nowMs, readVmHwmKb, readCmdline } from "./batch9_helpers";
import { runSuite as runDocumentCollections } from "./test_e2e_document_collections";
import { runSuite as runDomExceptionBindingShape } from "./test_e2e_domexception_binding_shape";
import { runSuite as runConstraintValidity } from "./test_e2e_constraint_validity";
import { runSuite as runChildrenOptionsSameobject } from "./test_e2e_children_options_sameobject";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerDocumentCollections(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDocumentCollections(19960, "/tmp/e2e-cp-19960", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDomExceptionBindingShape(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDomExceptionBindingShape(19961, "/tmp/e2e-cp-19961", case_filter);
    res.ms = nowMs() - t0;
}

fn workerConstraintValidity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runConstraintValidity(19962, "/tmp/e2e-cp-19962", case_filter);
    res.ms = nowMs() - t0;
}

fn workerChildrenOptionsSameobject(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runChildrenOptionsSameobject(19963, "/tmp/e2e-cp-19963", case_filter);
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

    if (matchSuite(suite_filter, "document_collections")) {
        th1 = std.Thread.spawn(cfg, workerDocumentCollections, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "domexception_binding_shape")) {
        th2 = std.Thread.spawn(cfg, workerDomExceptionBindingShape, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "constraint_validity")) {
        th3 = std.Thread.spawn(cfg, workerConstraintValidity, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "children_options_sameobject")) {
        th4 = std.Thread.spawn(cfg, workerChildrenOptionsSameobject, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH9 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  document_collections={any}({d}ms,ran={any}) domexception_binding_shape={any}({d}ms,ran={any}) constraint_validity={any}({d}ms,ran={any}) children_options_sameobject={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
