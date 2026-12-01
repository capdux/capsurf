import { nowMs, readVmHwmKb, readCmdline } from "./batch45_helpers";
import { runSuite as runLegacyCharsetUrlEncoding } from "./test_e2e_legacy_charset_url_encoding";
import { runSuite as runLegacyEventInit } from "./test_e2e_legacy_event_init";
import { runSuite as runLightDarkColorScheme } from "./test_e2e_light_dark_color_scheme";
import { runSuite as runLinkMediaScope } from "./test_e2e_link_media_scope";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerLegacyCharsetUrlEncoding(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLegacyCharsetUrlEncoding(19594, "/tmp/e2e-cp-19594", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLegacyEventInit(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLegacyEventInit(19595, "/tmp/e2e-cp-19595", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLightDarkColorScheme(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLightDarkColorScheme(19596, "/tmp/e2e-cp-19596", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLinkMediaScope(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLinkMediaScope(19597, "/tmp/e2e-cp-19597", case_filter);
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

    if (matchSuite(suite_filter, "legacy_charset_url_encoding")) {
        th1 = std.Thread.spawn(cfg, workerLegacyCharsetUrlEncoding, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "legacy_event_init")) {
        th2 = std.Thread.spawn(cfg, workerLegacyEventInit, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "light_dark_color_scheme")) {
        th3 = std.Thread.spawn(cfg, workerLightDarkColorScheme, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "link_media_scope")) {
        th4 = std.Thread.spawn(cfg, workerLinkMediaScope, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH45 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  legacy_charset_url_encoding={any}({d}ms,ran={any}) legacy_event_init={any}({d}ms,ran={any}) light_dark_color_scheme={any}({d}ms,ran={any}) link_media_scope={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );

    if (!r1.ok || !r2.ok || !r3.ok || !r4.ok) {
        std.process.exit(1);
    }
}
