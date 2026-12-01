import { nowMs, readVmHwmKb, readCmdline } from "./batch42_helpers";
import { runSuite as runKeyboardScroll } from "./test_e2e_keyboard_scroll";
import { runSuite as runKitesurfPageOps } from "./test_e2e_kitesurf_page_ops";
import { runSuite as runLabelActivationTrust } from "./test_e2e_label_activation_trust";
import { runSuite as runLabelSvgContentActivation } from "./test_e2e_label_svg_content_activation";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerKeyboardScroll(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runKeyboardScroll(19582, "/tmp/e2e-cp-19582", case_filter);
    res.ms = nowMs() - t0;
}

fn workerKitesurfPageOps(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runKitesurfPageOps(19583, "/tmp/e2e-cp-19583", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLabelActivationTrust(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLabelActivationTrust(19584, "/tmp/e2e-cp-19584", case_filter);
    res.ms = nowMs() - t0;
}

fn workerLabelSvgContentActivation(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runLabelSvgContentActivation(19585, "/tmp/e2e-cp-19585", case_filter);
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

    if (matchSuite(suite_filter, "keyboard_scroll")) {
        th1 = std.Thread.spawn(cfg, workerKeyboardScroll, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "kitesurf_page_ops")) {
        th2 = std.Thread.spawn(cfg, workerKitesurfPageOps, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "label_activation_trust")) {
        th3 = std.Thread.spawn(cfg, workerLabelActivationTrust, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "label_svg_content_activation")) {
        th4 = std.Thread.spawn(cfg, workerLabelSvgContentActivation, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH42 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  keyboard_scroll={any}({d}ms,ran={any}) kitesurf_page_ops={any}({d}ms,ran={any}) label_activation_trust={any}({d}ms,ran={any}) label_svg_content_activation={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );

    if ((r1.ran && !r1.ok) || (r2.ran && !r2.ok) || (r3.ran && !r3.ok) || (r4.ran && !r4.ok)) {
        std.process.exit(1);
    }
}
