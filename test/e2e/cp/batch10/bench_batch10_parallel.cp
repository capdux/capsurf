import { nowMs, readVmHwmKb, readCmdline } from "./batch10_helpers";
import { runSuite as runComputedStyleUsedValues } from "./test_e2e_computed_style_used_values";
import { runSuite as runCollectionNamedShadowing } from "./test_e2e_collection_named_shadowing";
import { runSuite as runCheckboxRemoveAttributeNs } from "./test_e2e_checkbox_remove_attribute_ns";
import { runSuite as runComputedStyleCache } from "./test_e2e_computed_style_cache";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerComputedStyleUsedValues(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runComputedStyleUsedValues(19970, "/tmp/e2e-cp-19970", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCollectionNamedShadowing(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCollectionNamedShadowing(19971, "/tmp/e2e-cp-19971", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCheckboxRemoveAttributeNs(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCheckboxRemoveAttributeNs(19972, "/tmp/e2e-cp-19972", case_filter);
    res.ms = nowMs() - t0;
}

fn workerComputedStyleCache(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runComputedStyleCache(19973, "/tmp/e2e-cp-19973", case_filter);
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

    if (matchSuite(suite_filter, "computed_style_used_values")) {
        th1 = std.Thread.spawn(cfg, workerComputedStyleUsedValues, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "collection_named_shadowing")) {
        th2 = std.Thread.spawn(cfg, workerCollectionNamedShadowing, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "checkbox_remove_attribute_ns")) {
        th3 = std.Thread.spawn(cfg, workerCheckboxRemoveAttributeNs, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "computed_style_cache")) {
        th4 = std.Thread.spawn(cfg, workerComputedStyleCache, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH10 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  computed_style_used_values={any}({d}ms,ran={any}) collection_named_shadowing={any}({d}ms,ran={any}) checkbox_remove_attribute_ns={any}({d}ms,ran={any}) computed_style_cache={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
