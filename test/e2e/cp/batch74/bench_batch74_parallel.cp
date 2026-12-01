import { nowMs, readVmHwmKb, readCmdline } from "./batch74_helpers";
import { runSuite as runCrossOriginFontCors } from "./test_e2e_cross_origin_font_cors";
import { runSuite as runCrossOriginRedirectShell } from "./test_e2e_cross_origin_redirect_shell";
import { runSuite as runCryptoKeyUsagesArray } from "./test_e2e_crypto_key_usages_array";
import { runSuite as runCssCounters } from "./test_e2e_css_counters";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerCrossOriginFontCors(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCrossOriginFontCors(19710, "/tmp/e2e-cp-19710", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCrossOriginRedirectShell(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCrossOriginRedirectShell(19711, "/tmp/e2e-cp-19711", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCryptoKeyUsagesArray(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCryptoKeyUsagesArray(19712, "/tmp/e2e-cp-19712", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssCounters(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssCounters(19713, "/tmp/e2e-cp-19713", case_filter);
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

    if (matchSuite(suite_filter, "cross_origin_font_cors")) {
        th1 = std.Thread.spawn(cfg, workerCrossOriginFontCors, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cross_origin_redirect_shell")) {
        th2 = std.Thread.spawn(cfg, workerCrossOriginRedirectShell, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "crypto_key_usages_array")) {
        th3 = std.Thread.spawn(cfg, workerCryptoKeyUsagesArray, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "css_counters")) {
        th4 = std.Thread.spawn(cfg, workerCssCounters, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH74 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  cross_origin_font_cors={any}({d}ms,ran={any}) cross_origin_redirect_shell={any}({d}ms,ran={any}) crypto_key_usages_array={any}({d}ms,ran={any}) css_counters={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
