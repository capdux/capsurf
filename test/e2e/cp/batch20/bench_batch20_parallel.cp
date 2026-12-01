import { nowMs, readVmHwmKb, readCmdline } from "./batch20_helpers";
import { runSuite as runAncestorDirLangRestyle } from "./test_e2e_ancestor_dir_lang_restyle";
import { runSuite as runAnchorPositioningParsing } from "./test_e2e_anchor_positioning_parsing";
import { runSuite as runAnonymousBlockStyleFlush } from "./test_e2e_anonymous_block_style_flush";
import { runSuite as runAssetImportStub } from "./test_e2e_asset_import_stub";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAncestorDirLangRestyle(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAncestorDirLangRestyle(19464, "/tmp/e2e-cp-19464", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAnchorPositioningParsing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAnchorPositioningParsing(19465, "/tmp/e2e-cp-19465", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAnonymousBlockStyleFlush(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAnonymousBlockStyleFlush(19466, "/tmp/e2e-cp-19466", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAssetImportStub(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAssetImportStub(19467, "/tmp/e2e-cp-19467", case_filter);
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

    if (matchSuite(suite_filter, "ancestor_dir_lang_restyle")) {
        th1 = std.Thread.spawn(cfg, workerAncestorDirLangRestyle, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "anchor_positioning_parsing")) {
        th2 = std.Thread.spawn(cfg, workerAnchorPositioningParsing, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "anonymous_block_style_flush")) {
        th3 = std.Thread.spawn(cfg, workerAnonymousBlockStyleFlush, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "asset_import_stub")) {
        th4 = std.Thread.spawn(cfg, workerAssetImportStub, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH20 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  ancestor_dir_lang_restyle={any}({d}ms,ran={any}) anchor_positioning_parsing={any}({d}ms,ran={any}) anonymous_block_style_flush={any}({d}ms,ran={any}) asset_import_stub={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
