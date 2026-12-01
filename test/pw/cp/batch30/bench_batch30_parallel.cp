import { runSuite as runPageNetworkIdle } from "./test_page_network_idle";
import { runSuite as runPageWaitForSelector1 } from "./test_page_wait_for_selector_1";
import { runSuite as runPageWaitForSelector2 } from "./test_page_wait_for_selector_2";
import { runSuite as runPageAriaSnapshotAi } from "./test_page_aria_snapshot_ai";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
    fn getenv(name: [*:0]const u8): ([*:0]const u8)?;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn readVmHwmKb(): u64 {
    const fp = fopen("/proc/self/status", "r") orelse return 0;
    defer * = fclose(fp);
    let buf: [4096]u8 = undefined;
    const n = fread(&buf, 1, buf.len, fp);
    const content = buf[0..n];
    let it = std.mem.splitScalar(u8, content, '\n');
    while (line := it.next()) {
        if (std.mem.startsWith(u8, line, "VmHWM:")) {
            const rest = std.mem.trim(u8, line["VmHWM:".len..], " \tkB");
            return std.fmt.parseInt(u64, rest, 10) catch 0;
        }
    }
    return 0;
}

struct ThreadRes {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
    ms: i64 = 0,
    ran: bool = false,
    case_filter: []const u8 = "",
}

fn workerPageNetworkIdle(res: *ThreadRes) {
    res.ran = true;
    const t0 = nowMs();
    const r = runPageNetworkIdle(19506, "/tmp/pw-cp-19506", res.case_filter);
    res.ok = r.ok;
    res.passed = r.passed;
    res.failed = r.failed;
    res.ms = nowMs() - t0;
}

fn workerPageWaitForSelector1(res: *ThreadRes) {
    res.ran = true;
    const t0 = nowMs();
    const r = runPageWaitForSelector1(19507, "/tmp/pw-cp-19507", res.case_filter);
    res.ok = r.ok;
    res.passed = r.passed;
    res.failed = r.failed;
    res.ms = nowMs() - t0;
}

fn workerPageWaitForSelector2(res: *ThreadRes) {
    res.ran = true;
    const t0 = nowMs();
    const r = runPageWaitForSelector2(19508, "/tmp/pw-cp-19508", res.case_filter);
    res.ok = r.ok;
    res.passed = r.passed;
    res.failed = r.failed;
    res.ms = nowMs() - t0;
}

fn workerPageAriaSnapshotAi(res: *ThreadRes) {
    res.ran = true;
    const t0 = nowMs();
    const r = runPageAriaSnapshotAi(19509, "/tmp/pw-cp-19509", res.case_filter);
    res.ok = r.ok;
    res.passed = r.passed;
    res.failed = r.failed;
    res.ms = nowMs() - t0;
}

fn matchesSuite(suite_filter: []const u8, suite_name: []const u8): bool {
    if (suite_filter.len == 0 || std.mem.eql(u8, suite_filter, "all")) return true;
    return std.mem.indexOf(u8, suite_name, suite_filter) != null;
}

pub fn main() {
    let suite_filter: []const u8 = "";
    if (v := getenv("PW_SUITE")) {
        suite_filter = std.mem.span(v);
    }
    let case_filter: []const u8 = "";
    if (v := getenv("PW_CASE")) {
        case_filter = std.mem.span(v);
    }

    let cmd_buf: [2048]u8 = undefined;
    if (fp := fopen("/proc/self/cmdline", "r")) {
        defer * = fclose(fp);
        const n = fread(&cmd_buf, 1, cmd_buf.len, fp);
        let it = std.mem.splitScalar(u8, cmd_buf[0..n], 0);
        * = it.next();
        while (arg := it.next()) {
            if (std.mem.startsWith(u8, arg, "--suite=")) {
                suite_filter = arg["--suite=".len..];
            } else if (std.mem.startsWith(u8, arg, "--case=")) {
                case_filter = arg["--case=".len..];
            }
        }
    }

    let r1 = ThreadRes{ case_filter: case_filter };
    let r2 = ThreadRes{ case_filter: case_filter };
    let r3 = ThreadRes{ case_filter: case_filter };
    let r4 = ThreadRes{ case_filter: case_filter };

    let th1: std.Thread? = null;
    let th2: std.Thread? = null;
    let th3: std.Thread? = null;
    let th4: std.Thread? = null;

    const p0: i64 = nowMs();
    if (matchesSuite(suite_filter, "page_network_idle")) {
        th1 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerPageNetworkIdle, .{&r1}) catch null;
    }
    if (matchesSuite(suite_filter, "page_wait_for_selector_1")) {
        th2 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerPageWaitForSelector1, .{&r2}) catch null;
    }
    if (matchesSuite(suite_filter, "page_wait_for_selector_2")) {
        th3 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerPageWaitForSelector2, .{&r3}) catch null;
    }
    if (matchesSuite(suite_filter, "page_aria_snapshot_ai")) {
        th4 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerPageAriaSnapshotAi, .{&r4}) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const peak_rss_kb: u64 = readVmHwmKb();

    std.debug.print(
        "\n=== PW BATCH30 PARALLEL (x4) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n",
        .{ par_ms, peak_rss_kb, @as(f64, @floatFromInt(peak_rss_kb)) / 1024.0 },
    );
    if (r1.ran) std.debug.print("  page_network_idle:        pass={d} fail={d} ({d}ms)\n", .{ r1.passed, r1.failed, r1.ms });
    if (r2.ran) std.debug.print("  page_wait_for_selector_1: pass={d} fail={d} ({d}ms)\n", .{ r2.passed, r2.failed, r2.ms });
    if (r3.ran) std.debug.print("  page_wait_for_selector_2: pass={d} fail={d} ({d}ms)\n", .{ r3.passed, r3.failed, r3.ms });
    if (r4.ran) std.debug.print("  page_aria_snapshot_ai:    pass={d} fail={d} ({d}ms)\n", .{ r4.passed, r4.failed, r4.ms });
}
