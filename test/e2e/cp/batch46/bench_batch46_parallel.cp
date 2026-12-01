import { nowMs, readVmHwmKb, readCmdline } from "./batch46_helpers";
import { runSuite as runLinkOnloadMedia } from "./test_e2e_link_onload_media";
import { runSuite as runLoadedWorkerEnv } from "./test_e2e_loaded_worker_env";
import { runSuite as runLoadEventPropagation } from "./test_e2e_load_event_propagation";
import { runSuite as runLocalTracing } from "./test_e2e_local_tracing";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerLinkOnloadMedia(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLinkOnloadMedia(19598, "/tmp/e2e-cp-19598", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLoadedWorkerEnv(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLoadedWorkerEnv(19599, "/tmp/e2e-cp-19599", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLoadEventPropagation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLoadEventPropagation(19600, "/tmp/e2e-cp-19600", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLocalTracing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLocalTracing(19601, "/tmp/e2e-cp-19601", case_filter);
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

    if (matchSuite(suite_filter, "link_onload_media")) {
        th1 = std.Thread.spawn(cfg, workerLinkOnloadMedia, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "loaded_worker_env")) {
        th2 = std.Thread.spawn(cfg, workerLoadedWorkerEnv, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "load_event_propagation")) {
        th3 = std.Thread.spawn(cfg, workerLoadEventPropagation, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "local_tracing")) {
        th4 = std.Thread.spawn(cfg, workerLocalTracing, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH46 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  link_onload_media={any}({d}ms,ran={any}) loaded_worker_env={any}({d}ms,ran={any}) load_event_propagation={any}({d}ms,ran={any}) local_tracing={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
