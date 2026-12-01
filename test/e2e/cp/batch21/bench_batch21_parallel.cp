import { nowMs, readVmHwmKb, readCmdline } from "./batch21_helpers";
import { runSuite as runAttributesLiveNamednodemap } from "./test_e2e_attributes_live_namednodemap";
import { runSuite as runAuthorWebfont } from "./test_e2e_author_webfont";
import { runSuite as runAuthorWebfontCustody } from "./test_e2e_author_webfont_custody";
import { runSuite as runAwaitedEvalMessageChannel } from "./test_e2e_awaited_eval_message_channel";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerAttributesLiveNamednodemap(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAttributesLiveNamednodemap(19468, "/tmp/e2e-cp-19468", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAuthorWebfont(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAuthorWebfont(19469, "/tmp/e2e-cp-19469", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAuthorWebfontCustody(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAuthorWebfontCustody(19470, "/tmp/e2e-cp-19470", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAwaitedEvalMessageChannel(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAwaitedEvalMessageChannel(19471, "/tmp/e2e-cp-19471", case_filter);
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

    if (matchSuite(suite_filter, "attributes_live_namednodemap")) {
        th1 = std.Thread.spawn(cfg, workerAttributesLiveNamednodemap, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "author_webfont")) {
        th2 = std.Thread.spawn(cfg, workerAuthorWebfont, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "author_webfont_custody")) {
        th3 = std.Thread.spawn(cfg, workerAuthorWebfontCustody, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "awaited_eval_message_channel")) {
        th4 = std.Thread.spawn(cfg, workerAwaitedEvalMessageChannel, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH21 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  attributes_live_namednodemap={any}({d}ms,ran={any}) author_webfont={any}({d}ms,ran={any}) author_webfont_custody={any}({d}ms,ran={any}) awaited_eval_message_channel={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
