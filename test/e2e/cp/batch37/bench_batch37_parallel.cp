import { nowMs, readVmHwmKb, readCmdline } from "./batch37_helpers";
import { runSuite as runIdlConformance } from "./test_e2e_idl_conformance";
import { runSuite as runIdlInterfaceShape } from "./test_e2e_idl_interface_shape";
import { runSuite as runIframeDomReclaim } from "./test_e2e_iframe_dom_reclaim";
import { runSuite as runIframeLegacyCharset } from "./test_e2e_iframe_legacy_charset";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerIdlConformance(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIdlConformance(19562, "/tmp/e2e-cp-19562", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIdlInterfaceShape(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIdlInterfaceShape(19563, "/tmp/e2e-cp-19563", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIframeDomReclaim(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIframeDomReclaim(19564, "/tmp/e2e-cp-19564", case_filter);
    res.ms = nowMs() - t0;
}

fn workerIframeLegacyCharset(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runIframeLegacyCharset(19565, "/tmp/e2e-cp-19565", case_filter);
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

    if (matchSuite(suite_filter, "idl_conformance")) {
        th1 = std.Thread.spawn(cfg, workerIdlConformance, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "idl_interface_shape")) {
        th2 = std.Thread.spawn(cfg, workerIdlInterfaceShape, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "iframe_dom_reclaim")) {
        th3 = std.Thread.spawn(cfg, workerIframeDomReclaim, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "iframe_legacy_charset")) {
        th4 = std.Thread.spawn(cfg, workerIframeLegacyCharset, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH37 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  idl_conformance={any}({d}ms,ran={any}) idl_interface_shape={any}({d}ms,ran={any}) iframe_dom_reclaim={any}({d}ms,ran={any}) iframe_legacy_charset={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
