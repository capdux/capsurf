import { nowMs, readVmHwmKb, readCmdline } from "./batch62_helpers";
import { runSuite as runSizeContainerAbspos } from "./test_e2e_size_container_abspos";
import { runSuite as runSlowDocumentHeaders } from "./test_e2e_slow_document_headers";
import { runSuite as runSourceDimensions } from "./test_e2e_source_dimensions";
import { runSuite as runSourceScriptPipeline } from "./test_e2e_source_script_pipeline";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSizeContainerAbspos(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSizeContainerAbspos(19662, "/tmp/e2e-cp-19662", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSlowDocumentHeaders(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSlowDocumentHeaders(19663, "/tmp/e2e-cp-19663", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSourceDimensions(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSourceDimensions(19664, "/tmp/e2e-cp-19664", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSourceScriptPipeline(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSourceScriptPipeline(19665, "/tmp/e2e-cp-19665", case_filter);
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

    if (matchSuite(suite_filter, "size_container_abspos")) {
        th1 = std.Thread.spawn(cfg, workerSizeContainerAbspos, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "slow_document_headers")) {
        th2 = std.Thread.spawn(cfg, workerSlowDocumentHeaders, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "source_dimensions")) {
        th3 = std.Thread.spawn(cfg, workerSourceDimensions, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "source_script_pipeline")) {
        th4 = std.Thread.spawn(cfg, workerSourceScriptPipeline, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH62 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  size_container_abspos={any}({d}ms,ran={any}) slow_document_headers={any}({d}ms,ran={any}) source_dimensions={any}({d}ms,ran={any}) source_script_pipeline={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
