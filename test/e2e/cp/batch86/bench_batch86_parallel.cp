import { nowMs, readVmHwmKb, readCmdline } from "./batch86_helpers";
import { runSuite as runNavigateIsolateDeath } from "./test_e2e_navigate_isolate_death";
import { runSuite as runNavigateReplyShape } from "./test_e2e_navigate_reply_shape";
import { runSuite as runPrivateNetwork } from "./test_e2e_private_network";
import { runSuite as runPseudoTextFontArrival } from "./test_e2e_pseudo_text_font_arrival";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerNavigateIsolateDeath(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigateIsolateDeath(19758, "/tmp/e2e-cp-19758", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNavigateReplyShape(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigateReplyShape(19759, "/tmp/e2e-cp-19759", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPrivateNetwork(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPrivateNetwork(19760, "/tmp/e2e-cp-19760", case_filter);
    res.ms = nowMs() - t0;
}

fn workerPseudoTextFontArrival(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runPseudoTextFontArrival(19761, "/tmp/e2e-cp-19761", case_filter);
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

    if (matchSuite(suite_filter, "navigate_isolate_death")) {
        th1 = std.Thread.spawn(cfg, workerNavigateIsolateDeath, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "navigate_reply_shape")) {
        th2 = std.Thread.spawn(cfg, workerNavigateReplyShape, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "private_network")) {
        th3 = std.Thread.spawn(cfg, workerPrivateNetwork, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "pseudo_text_font_arrival")) {
        th4 = std.Thread.spawn(cfg, workerPseudoTextFontArrival, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH86 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  navigate_isolate_death={any}({d}ms,ran={any}) navigate_reply_shape={any}({d}ms,ran={any}) private_network={any}({d}ms,ran={any}) pseudo_text_font_arrival={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
