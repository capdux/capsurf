import { nowMs, readVmHwmKb, readCmdline } from "./batch67_helpers";
import { runSuite as runWebBotAuth } from "./test_e2e_web_bot_auth";
import { runSuite as runWebfontLink } from "./test_e2e_webfont_link";
import { runSuite as runWebkitBoxLineClamp } from "./test_e2e_webkit_box_line_clamp";
import { runSuite as runWebmcp } from "./test_e2e_webmcp";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerWebBotAuth(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebBotAuth(19682, "/tmp/e2e-cp-19682", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWebfontLink(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebfontLink(19683, "/tmp/e2e-cp-19683", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWebkitBoxLineClamp(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebkitBoxLineClamp(19684, "/tmp/e2e-cp-19684", case_filter);
    res.ms = nowMs() - t0;
}

fn workerWebmcp(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runWebmcp(19685, "/tmp/e2e-cp-19685", case_filter);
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

    if (matchSuite(suite_filter, "web_bot_auth")) {
        th1 = std.Thread.spawn(cfg, workerWebBotAuth, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "webfont_link")) {
        th2 = std.Thread.spawn(cfg, workerWebfontLink, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "webkit_box_line_clamp")) {
        th3 = std.Thread.spawn(cfg, workerWebkitBoxLineClamp, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "webmcp")) {
        th4 = std.Thread.spawn(cfg, workerWebmcp, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH67 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  web_bot_auth={any}({d}ms,ran={any}) webfont_link={any}({d}ms,ran={any}) webkit_box_line_clamp={any}({d}ms,ran={any}) webmcp={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
