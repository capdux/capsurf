import { nowMs, readVmHwmKb, readCmdline } from "./batch59_helpers";
import { runSuite as runScriptFontDir } from "./test_e2e_script_font_dir";
import { runSuite as runScriptGate } from "./test_e2e_script_gate";
import { runSuite as runScriptInsertedTextFonts } from "./test_e2e_script_inserted_text_fonts";
import { runSuite as runScriptNavigationTab } from "./test_e2e_script_navigation_tab";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerScriptFontDir(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScriptFontDir(19650, "/tmp/e2e-cp-19650", case_filter);
    res.ms = nowMs() - t0;
}

fn workerScriptGate(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScriptGate(19651, "/tmp/e2e-cp-19651", case_filter);
    res.ms = nowMs() - t0;
}

fn workerScriptInsertedTextFonts(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScriptInsertedTextFonts(19652, "/tmp/e2e-cp-19652", case_filter);
    res.ms = nowMs() - t0;
}

fn workerScriptNavigationTab(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runScriptNavigationTab(19653, "/tmp/e2e-cp-19653", case_filter);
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

    if (matchSuite(suite_filter, "script_font_dir")) {
        th1 = std.Thread.spawn(cfg, workerScriptFontDir, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "script_gate")) {
        th2 = std.Thread.spawn(cfg, workerScriptGate, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "script_inserted_text_fonts")) {
        th3 = std.Thread.spawn(cfg, workerScriptInsertedTextFonts, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "script_navigation_tab")) {
        th4 = std.Thread.spawn(cfg, workerScriptNavigationTab, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH59 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  script_font_dir={any}({d}ms,ran={any}) script_gate={any}({d}ms,ran={any}) script_inserted_text_fonts={any}({d}ms,ran={any}) script_navigation_tab={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
