import { nowMs, readVmHwmKb, readCmdline } from "./batch50_helpers";
import { runSuite as runNavigatorUserAgentData } from "./test_e2e_navigator_user_agent_data";
import { runSuite as runNoCorsOpaque } from "./test_e2e_no_cors_opaque";
import { runSuite as runOopifDocumentKind } from "./test_e2e_oopif_document_kind";
import { runSuite as runOpaqueImageRender } from "./test_e2e_opaque_image_render";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerNavigatorUserAgentData(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNavigatorUserAgentData(19614, "/tmp/e2e-cp-19614", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNoCorsOpaque(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNoCorsOpaque(19615, "/tmp/e2e-cp-19615", case_filter);
    res.ms = nowMs() - t0;
}

fn workerOopifDocumentKind(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runOopifDocumentKind(19616, "/tmp/e2e-cp-19616", case_filter);
    res.ms = nowMs() - t0;
}

fn workerOpaqueImageRender(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runOpaqueImageRender(19617, "/tmp/e2e-cp-19617", case_filter);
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

    if (matchSuite(suite_filter, "navigator_user_agent_data")) {
        th1 = std.Thread.spawn(cfg, workerNavigatorUserAgentData, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "no_cors_opaque")) {
        th2 = std.Thread.spawn(cfg, workerNoCorsOpaque, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "oopif_document_kind")) {
        th3 = std.Thread.spawn(cfg, workerOopifDocumentKind, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "opaque_image_render")) {
        th4 = std.Thread.spawn(cfg, workerOpaqueImageRender, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH50 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  navigator_user_agent_data={any}({d}ms,ran={any}) no_cors_opaque={any}({d}ms,ran={any}) oopif_document_kind={any}({d}ms,ran={any}) opaque_image_render={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
