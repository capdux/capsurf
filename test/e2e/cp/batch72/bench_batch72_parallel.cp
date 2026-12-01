import { nowMs, readVmHwmKb, readCmdline } from "./batch72_helpers";
import { runSuite as runContextLifecycle } from "./test_e2e_context_lifecycle";
import { runSuite as runCookiePrivateSuffix } from "./test_e2e_cookie_private_suffix";
import { runSuite as runCookieRedirectDomain } from "./test_e2e_cookie_redirect_domain";
import { runSuite as runCookieSamesiteRedirect } from "./test_e2e_cookie_samesite_redirect";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerContextLifecycle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runContextLifecycle(19702, "/tmp/e2e-cp-19702", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCookiePrivateSuffix(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCookiePrivateSuffix(19703, "/tmp/e2e-cp-19703", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCookieRedirectDomain(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCookieRedirectDomain(19704, "/tmp/e2e-cp-19704", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCookieSamesiteRedirect(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCookieSamesiteRedirect(19705, "/tmp/e2e-cp-19705", case_filter);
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

    if (matchSuite(suite_filter, "context_lifecycle")) {
        th1 = std.Thread.spawn(cfg, workerContextLifecycle, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cookie_private_suffix")) {
        th2 = std.Thread.spawn(cfg, workerCookiePrivateSuffix, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cookie_redirect_domain")) {
        th3 = std.Thread.spawn(cfg, workerCookieRedirectDomain, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cookie_samesite_redirect")) {
        th4 = std.Thread.spawn(cfg, workerCookieSamesiteRedirect, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH72 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  context_lifecycle={any}({d}ms,ran={any}) cookie_private_suffix={any}({d}ms,ran={any}) cookie_redirect_domain={any}({d}ms,ran={any}) cookie_samesite_redirect={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
