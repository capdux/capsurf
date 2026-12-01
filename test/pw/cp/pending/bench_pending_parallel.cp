import { runSuite as runBasic } from "./test_page_basic_pending";
import { runSuite as runHeaders } from "./test_extra_headers_pending";
import { runSuite as runScreenshot } from "./test_screenshot_pending";
import { runSuite as runClick } from "./test_click_pending";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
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
    ms: i64 = 0,
}

fn workerBasic(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runBasic(19474, "/tmp/pw-cp-19474");
    res.ms = nowMs() - t0;
}

fn workerHeaders(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runHeaders(19475, "/tmp/pw-cp-19475");
    res.ms = nowMs() - t0;
}

fn workerScreenshot(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runScreenshot(19476, "/tmp/pw-cp-19476");
    res.ms = nowMs() - t0;
}

fn workerClick(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runClick(19477, "/tmp/pw-cp-19477");
    res.ms = nowMs() - t0;
}

pub fn main() {
    let r1: ThreadRes = ThreadRes{};
    let r2: ThreadRes = ThreadRes{};
    let r3: ThreadRes = ThreadRes{};
    let r4: ThreadRes = ThreadRes{};

    const p0: i64 = nowMs();
    const th1: std.Thread = std.Thread.spawn(.{}, workerBasic, .{&r1}) catch return;
    const th2: std.Thread = std.Thread.spawn(.{}, workerHeaders, .{&r2}) catch return;
    const th3: std.Thread = std.Thread.spawn(.{}, workerScreenshot, .{&r3}) catch return;
    const th4: std.Thread = std.Thread.spawn(.{}, workerClick, .{&r4}) catch return;
    th1.join();
    th2.join();
    th3.join();
    th4.join();
    const par_ms: i64 = nowMs() - p0;
    const peak_rss_kb: u64 = readVmHwmKb();

    std.debug.print(
        "\n=== PW PENDING PARALLEL (x4) === total={d}ms | peak_rss={d}KB ({d:.2}MB)\n",
        .{ par_ms, peak_rss_kb, @as(f64, @floatFromInt(peak_rss_kb)) / 1024.0 },
    );
    std.debug.print(
        "  basic={any}({d}ms) headers={any}({d}ms) screenshot={any}({d}ms) click={any}({d}ms)\n",
        .{ r1.ok, r1.ms, r2.ok, r2.ms, r3.ok, r3.ms, r4.ok, r4.ms },
    );
}
