import { nowMs, readVmHwmKb, readCmdline } from "./batch76_helpers";
import { runSuite as runClassicSeedWalk } from "./test_e2e_classic_seed_walk";
import { runSuite as runCssTypedOm } from "./test_e2e_css_typed_om";
import { runSuite as runCssomCounterStyleRule } from "./test_e2e_cssom_counter_style_rule";
import { runSuite as runCssomPageRules } from "./test_e2e_cssom_page_rules";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerClassicSeedWalk(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runClassicSeedWalk(19718, "/tmp/e2e-cp-19718", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssTypedOm(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssTypedOm(19719, "/tmp/e2e-cp-19719", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssomCounterStyleRule(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssomCounterStyleRule(19720, "/tmp/e2e-cp-19720", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssomPageRules(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssomPageRules(19721, "/tmp/e2e-cp-19721", case_filter);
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

    if (matchSuite(suite_filter, "classic_seed_walk")) {
        th1 = std.Thread.spawn(cfg, workerClassicSeedWalk, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "css_typed_om")) {
        th2 = std.Thread.spawn(cfg, workerCssTypedOm, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cssom_counter_style_rule")) {
        th3 = std.Thread.spawn(cfg, workerCssomCounterStyleRule, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cssom_page_rules")) {
        th4 = std.Thread.spawn(cfg, workerCssomPageRules, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH76 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  classic_seed_walk={any}({d}ms,ran={any}) css_typed_om={any}({d}ms,ran={any}) cssom_counter_style_rule={any}({d}ms,ran={any}) cssom_page_rules={any}({d}ms,ran={any})\n",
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
