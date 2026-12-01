import { nowMs, readVmHwmKb, readCmdline } from "./batch91_helpers";
import { runSuite as runSvgSpriteIcons } from "./test_e2e_svg_sprite_icons";
import { runSuite as runSvgTextEscape } from "./test_e2e_svg_text_escape";
import { runSuite as runTabFocus } from "./test_e2e_tab_focus";
import { runSuite as runTableAnonymousBoxes } from "./test_e2e_table_anonymous_boxes";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerSvgSpriteIcons(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgSpriteIcons(19778, 20778, "/tmp/e2e-cp-19778", case_filter);
    res.ms = nowMs() - t0;
}

fn workerSvgTextEscape(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runSvgTextEscape(19779, "/tmp/e2e-cp-19779", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTabFocus(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTabFocus(19780, "/tmp/e2e-cp-19780", case_filter);
    res.ms = nowMs() - t0;
}

fn workerTableAnonymousBoxes(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runTableAnonymousBoxes(19781, "/tmp/e2e-cp-19781", case_filter);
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

    if (matchSuite(suite_filter, "svg_sprite_icons")) {
        th1 = std.Thread.spawn(cfg, workerSvgSpriteIcons, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "svg_text_escape")) {
        th2 = std.Thread.spawn(cfg, workerSvgTextEscape, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "tab_focus")) {
        th3 = std.Thread.spawn(cfg, workerTabFocus, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "table_anonymous_boxes")) {
        th4 = std.Thread.spawn(cfg, workerTableAnonymousBoxes, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH91 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  svg_sprite_icons={any}({d}ms,ran={any}) svg_text_escape={any}({d}ms,ran={any}) tab_focus={any}({d}ms,ran={any}) table_anonymous_boxes={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
