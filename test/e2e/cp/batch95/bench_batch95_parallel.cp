import { nowMs, readVmHwmKb, readCmdline } from "./batch95_helpers";
import { runSuite as runXhtmlDoctypeParserRouting } from "./test_e2e_xhtml_doctype_parser_routing";
import { runSuite as runBridgeArrayLazy } from "./test_e2e_bridge_array_lazy";
import { runSuite as runBridgeConstruct } from "./test_e2e_bridge_construct";
import { runSuite as runBridgeFnName } from "./test_e2e_bridge_fn_name";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerXhtmlDoctypeParserRouting(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runXhtmlDoctypeParserRouting(19794, "/tmp/e2e-cp-19794", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeArrayLazy(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeArrayLazy(19795, "/tmp/e2e-cp-19795", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeConstruct(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeConstruct(19796, "/tmp/e2e-cp-19796", case_filter);
    res.ms = nowMs() - t0;
}

fn workerBridgeFnName(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runBridgeFnName(19797, "/tmp/e2e-cp-19797", case_filter);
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

    if (matchSuite(suite_filter, "xhtml_doctype_parser_routing")) {
        th1 = std.Thread.spawn(cfg, workerXhtmlDoctypeParserRouting, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_array_lazy")) {
        th2 = std.Thread.spawn(cfg, workerBridgeArrayLazy, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_construct")) {
        th3 = std.Thread.spawn(cfg, workerBridgeConstruct, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "bridge_fn_name")) {
        th4 = std.Thread.spawn(cfg, workerBridgeFnName, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH95 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  xhtml_doctype_parser_routing={any}({d}ms,ran={any}) bridge_array_lazy={any}({d}ms,ran={any}) bridge_construct={any}({d}ms,ran={any}) bridge_fn_name={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
