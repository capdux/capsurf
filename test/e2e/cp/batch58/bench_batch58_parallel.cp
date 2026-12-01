import { nowMs, readVmHwmKb, readCmdline } from "./batch58_helpers";
import { runSuite as runSceneStreamIdleFrames } from "./test_e2e_scene_stream_idle_frames";
import { runSuite as runSceneStreamPartials } from "./test_e2e_scene_stream_partials";
import { runSuite as runScreencastPartialImage } from "./test_e2e_screencast_partial_image";
import { runSuite as runScriptElementIdl } from "./test_e2e_script_element_idl";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSceneStreamIdleFrames(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSceneStreamIdleFrames(19646, "/tmp/e2e-cp-19646", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSceneStreamPartials(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSceneStreamPartials(19647, "/tmp/e2e-cp-19647", case_filter);
    res.ms = nowMs() - t0;
}

fn workerScreencastPartialImage(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScreencastPartialImage(19648, "/tmp/e2e-cp-19648", case_filter);
    res.ms = nowMs() - t0;
}

fn workerScriptElementIdl(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScriptElementIdl(19649, "/tmp/e2e-cp-19649", case_filter);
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

    if (matchSuite(suite_filter, "scene_stream_idle_frames")) {
        th1 = std.Thread.spawn(cfg, workerSceneStreamIdleFrames, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "scene_stream_partials")) {
        th2 = std.Thread.spawn(cfg, workerSceneStreamPartials, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "screencast_partial_image")) {
        th3 = std.Thread.spawn(cfg, workerScreencastPartialImage, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "script_element_idl")) {
        th4 = std.Thread.spawn(cfg, workerScriptElementIdl, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH58 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  scene_stream_idle_frames={any}({d}ms,ran={any}) scene_stream_partials={any}({d}ms,ran={any}) screencast_partial_image={any}({d}ms,ran={any}) script_element_idl={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
