import { nowMs, readVmHwmKb, readCmdline } from "./batch57_helpers";
import { runSuite as runRendererLaziness } from "./test_e2e_renderer_laziness";
import { runSuite as runRenderResourceScope } from "./test_e2e_render_resource_scope";
import { runSuite as runReplacedDisplayTable } from "./test_e2e_replaced_display_table";
import { runSuite as runSameDocumentOrigin } from "./test_e2e_same_document_origin";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerRendererLaziness(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRendererLaziness(19642, "/tmp/e2e-cp-19642", case_filter);
    res.ms = nowMs() - t0;
}

fn workerRenderResourceScope(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runRenderResourceScope(19643, "/tmp/e2e-cp-19643", case_filter);
    res.ms = nowMs() - t0;
}

fn workerReplacedDisplayTable(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runReplacedDisplayTable(19644, "/tmp/e2e-cp-19644", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSameDocumentOrigin(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSameDocumentOrigin(19645, "/tmp/e2e-cp-19645", case_filter);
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

    if (matchSuite(suite_filter, "renderer_laziness")) {
        th1 = std.Thread.spawn(cfg, workerRendererLaziness, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "render_resource_scope")) {
        th2 = std.Thread.spawn(cfg, workerRenderResourceScope, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "replaced_display_table")) {
        th3 = std.Thread.spawn(cfg, workerReplacedDisplayTable, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "same_document_origin")) {
        th4 = std.Thread.spawn(cfg, workerSameDocumentOrigin, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH57 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  renderer_laziness={any}({d}ms,ran={any}) render_resource_scope={any}({d}ms,ran={any}) replaced_display_table={any}({d}ms,ran={any}) same_document_origin={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
