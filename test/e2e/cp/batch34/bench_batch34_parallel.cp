import { nowMs, readVmHwmKb, readCmdline } from "./batch34_helpers";
import { runSuite as runFixedPositionViewport } from "./test_e2e_fixed_position_viewport";
import { runSuite as runFixtureScriptEscaping } from "./test_e2e_fixture_script_escaping";
import { runSuite as runFlexSvgIntrinsic } from "./test_e2e_flex_svg_intrinsic";
import { runSuite as runGatewayFontShaping } from "./test_e2e_gateway_font_shaping";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerFixedPositionViewport(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFixedPositionViewport(19550, "/tmp/e2e-cp-19550", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFixtureScriptEscaping(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFixtureScriptEscaping(19551, "/tmp/e2e-cp-19551", case_filter);
    res.ms = nowMs() - t0;
}

fn workerFlexSvgIntrinsic(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runFlexSvgIntrinsic(19552, "/tmp/e2e-cp-19552", case_filter);
    res.ms = nowMs() - t0;
}

fn workerGatewayFontShaping(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runGatewayFontShaping(19553, "/tmp/e2e-cp-19553", case_filter);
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

    if (matchSuite(suite_filter, "fixed_position_viewport")) {
        th1 = std.Thread.spawn(cfg, workerFixedPositionViewport, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "fixture_script_escaping")) {
        th2 = std.Thread.spawn(cfg, workerFixtureScriptEscaping, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "flex_svg_intrinsic")) {
        th3 = std.Thread.spawn(cfg, workerFlexSvgIntrinsic, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "gateway_font_shaping")) {
        th4 = std.Thread.spawn(cfg, workerGatewayFontShaping, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH34 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  fixed_position_viewport={any}({d}ms,ran={any}) fixture_script_escaping={any}({d}ms,ran={any}) flex_svg_intrinsic={any}({d}ms,ran={any}) gateway_font_shaping={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
