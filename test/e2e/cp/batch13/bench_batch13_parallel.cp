import { nowMs, readVmHwmKb, readCmdline } from "./batch13_helpers";
import { runSuite as runHtmlElementChain } from "./test_e2e_html_element_chain";
import { runSuite as runElementOwnProperties } from "./test_e2e_element_own_properties";
import { runSuite as runDomparserFragmentRemoveChild } from "./test_e2e_domparser_fragment_remove_child";
import { runSuite as runFlexWrapStretchFit } from "./test_e2e_flex_wrap_stretch_fit";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerHtmlElementChain(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHtmlElementChain(19400, "/tmp/e2e-cp-19400", case_filter);
    res.ms = nowMs() - t0;
}

fn workerElementOwnProperties(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runElementOwnProperties(19401, "/tmp/e2e-cp-19401", case_filter);
    res.ms = nowMs() - t0;
}

fn workerDomparserFragmentRemoveChild(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDomparserFragmentRemoveChild(19402, "/tmp/e2e-cp-19402", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFlexWrapStretchFit(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFlexWrapStretchFit(19403, "/tmp/e2e-cp-19403", case_filter);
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

    if (matchSuite(suite_filter, "html_element_chain")) {
        th1 = std.Thread.spawn(cfg, workerHtmlElementChain, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "element_own_properties")) {
        th2 = std.Thread.spawn(cfg, workerElementOwnProperties, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "domparser_fragment_remove_child")) {
        th3 = std.Thread.spawn(cfg, workerDomparserFragmentRemoveChild, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "flex_wrap_stretch_fit")) {
        th4 = std.Thread.spawn(cfg, workerFlexWrapStretchFit, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH13 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  html_element_chain={any}({d}ms,ran={any}) element_own_properties={any}({d}ms,ran={any}) domparser_fragment_remove_child={any}({d}ms,ran={any}) flex_wrap_stretch_fit={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
