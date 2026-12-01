import { nowMs, readVmHwmKb, readCmdline } from "./batch16_helpers";
import { runSuite as runAttrTypeUrl } from "./test_e2e_attr_type_url";
import { runSuite as runAnchorInvalidUrlProtocol } from "./test_e2e_anchor_invalid_url_protocol";
import { runSuite as runSvgAnimatedString } from "./test_e2e_svg_animated_string";
import { runSuite as runNoSetImmediate } from "./test_e2e_no_set_immediate";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAttrTypeUrl(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAttrTypeUrl(19430, "/tmp/e2e-cp-19430", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAnchorInvalidUrlProtocol(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAnchorInvalidUrlProtocol(19431, "/tmp/e2e-cp-19431", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgAnimatedString(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgAnimatedString(19432, "/tmp/e2e-cp-19432", case_filter);
    res.ms = nowMs() - t0;
}

fn workerNoSetImmediate(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runNoSetImmediate(19433, "/tmp/e2e-cp-19433", case_filter);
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

    if (matchSuite(suite_filter, "attr_type_url")) {
        th1 = std.Thread.spawn(cfg, workerAttrTypeUrl, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "anchor_invalid_url_protocol")) {
        th2 = std.Thread.spawn(cfg, workerAnchorInvalidUrlProtocol, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_animated_string")) {
        th3 = std.Thread.spawn(cfg, workerSvgAnimatedString, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "no_set_immediate")) {
        th4 = std.Thread.spawn(cfg, workerNoSetImmediate, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH16 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  attr_type_url={any}({d}ms,ran={any}) anchor_invalid_url_protocol={any}({d}ms,ran={any}) svg_animated_string={any}({d}ms,ran={any}) no_set_immediate={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
