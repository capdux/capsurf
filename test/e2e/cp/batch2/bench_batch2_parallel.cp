import { nowMs, readVmHwmKb } from "./batch2_helpers";
import { runSuite as runDomRect } from "./test_e2e_dom_rect";
import { runSuite as runAttrs } from "./test_e2e_attributes_namednodemap";
import { runSuite as runCssom } from "./test_e2e_cssom_cascade";
import { runSuite as runMouse } from "./test_e2e_mouse_input";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerDomRect(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runDomRect(19880, "/tmp/e2e-cp-19880", case_filter);
    res.ms = nowMs() - t0;
}

fn workerAttrs(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runAttrs(19881, "/tmp/e2e-cp-19881", case_filter);
    res.ms = nowMs() - t0;
}

fn workerCssom(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runCssom(19882, "/tmp/e2e-cp-19882", case_filter);
    res.ms = nowMs() - t0;
}

fn workerMouse(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runMouse(19883, "/tmp/e2e-cp-19883", case_filter);
    res.ms = nowMs() - t0;
}

fn matchSuite(suite_filter: []const u8, name: []const u8): bool {
    if (suite_filter.len == 0) return true;
    return std.mem.indexOf(u8, name, suite_filter) != null;
}

@c {
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
}

pub fn main() {
    let suite_buf: [256]u8 = undefined;
    let suite_len: usize = 0;
    let case_buf: [256]u8 = undefined;
    let case_len: usize = 0;

    let cmd_buf: [4096]u8 = undefined;
    if (fp := fopen("/proc/self/cmdline", "r")) {
        const n = fread(&cmd_buf, 1, cmd_buf.len, fp);
        * = fclose(fp);
        let it = std.mem.splitScalar(u8, cmd_buf[0..n], 0);
        while (arg := it.next()) {
            if (std.mem.startsWith(u8, arg, "--suite=")) {
                const v = arg["--suite=".len..];
                const copy_n = @min(v.len, suite_buf.len);
                @memcpy(suite_buf[0..copy_n], v[0..copy_n]);
                suite_len = copy_n;
            } else if (std.mem.startsWith(u8, arg, "--case=")) {
                const v = arg["--case=".len..];
                const copy_n = @min(v.len, case_buf.len);
                @memcpy(case_buf[0..copy_n], v[0..copy_n]);
                case_len = copy_n;
            }
        }
    }
    const suite_filter = suite_buf[0..suite_len];
    const case_filter = case_buf[0..case_len];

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

    if (matchSuite(suite_filter, "dom_rect")) {
        th1 = std.Thread.spawn(cfg, workerDomRect, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "attributes_namednodemap")) {
        th2 = std.Thread.spawn(cfg, workerAttrs, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "cssom_cascade")) {
        th3 = std.Thread.spawn(cfg, workerCssom, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "mouse_input")) {
        th4 = std.Thread.spawn(cfg, workerMouse, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH2 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  dom_rect={any}({d}ms,ran={any}) attributes_namednodemap={any}({d}ms,ran={any}) cssom_cascade={any}({d}ms,ran={any}) mouse_input={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
