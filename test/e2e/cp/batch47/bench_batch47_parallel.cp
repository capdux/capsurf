import { nowMs, readVmHwmKb, readCmdline } from "./batch47_helpers";
import { runSuite as runLocationAssignNavigates } from "./test_e2e_location_assign_navigates";
import { runSuite as runMediaTextTracks } from "./test_e2e_media_text_tracks";
import { runSuite as runMessageChannelTaskQueue } from "./test_e2e_message_channel_task_queue";
import { runSuite as runModulepreloadIntegrity } from "./test_e2e_modulepreload_integrity";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerLocationAssignNavigates(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLocationAssignNavigates(19602, "/tmp/e2e-cp-19602", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMediaTextTracks(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMediaTextTracks(19603, "/tmp/e2e-cp-19603", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMessageChannelTaskQueue(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMessageChannelTaskQueue(19604, "/tmp/e2e-cp-19604", case_filter);
    res.ms = nowMs() - t0;
}

fn workerModulepreloadIntegrity(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runModulepreloadIntegrity(19605, "/tmp/e2e-cp-19605", case_filter);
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

    if (matchSuite(suite_filter, "location_assign_navigates")) {
        th1 = std.Thread.spawn(cfg, workerLocationAssignNavigates, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "media_text_tracks")) {
        th2 = std.Thread.spawn(cfg, workerMediaTextTracks, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "message_channel_task_queue")) {
        th3 = std.Thread.spawn(cfg, workerMessageChannelTaskQueue, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "modulepreload_integrity")) {
        th4 = std.Thread.spawn(cfg, workerModulepreloadIntegrity, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH47 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  location_assign_navigates={any}({d}ms,ran={any}) media_text_tracks={any}({d}ms,ran={any}) message_channel_task_queue={any}({d}ms,ran={any}) modulepreload_integrity={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
