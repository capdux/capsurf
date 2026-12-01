import { nowMs, readVmHwmKb, readCmdline } from "./batch25_helpers";
import { runSuite as runCanvasBatchSources } from "./test_e2e_canvas_batch_sources";
import { runSuite as runCanvasDetachedReadback } from "./test_e2e_canvas_detached_readback";
import { runSuite as runCanvasImageBytes } from "./test_e2e_canvas_image_bytes";
import { runSuite as runCanvasImageDataBigint } from "./test_e2e_canvas_image_data_bigint";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCanvasBatchSources(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasBatchSources(19514, "/tmp/e2e-cp-19514", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCanvasDetachedReadback(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasDetachedReadback(19515, "/tmp/e2e-cp-19515", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCanvasImageBytes(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasImageBytes(19516, "/tmp/e2e-cp-19516", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCanvasImageDataBigint(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCanvasImageDataBigint(19517, "/tmp/e2e-cp-19517", case_filter);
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

    if (matchSuite(suite_filter, "canvas_batch_sources")) {
        th1 = std.Thread.spawn(cfg, workerCanvasBatchSources, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "canvas_detached_readback")) {
        th2 = std.Thread.spawn(cfg, workerCanvasDetachedReadback, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "canvas_image_bytes")) {
        th3 = std.Thread.spawn(cfg, workerCanvasImageBytes, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "canvas_image_data_bigint")) {
        th4 = std.Thread.spawn(cfg, workerCanvasImageDataBigint, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH25 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  canvas_batch_sources={any}({d}ms,ran={any}) canvas_detached_readback={any}({d}ms,ran={any}) canvas_image_bytes={any}({d}ms,ran={any}) canvas_image_data_bigint={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
