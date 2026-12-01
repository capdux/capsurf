import { runSuite as runPageDispatchEvent } from "./test_page_dispatchevent";
import { runSuite as runPageListeners } from "./test_page_listeners";
import { runSuite as runPageSetContent } from "./test_page_set_content";
import { runSuite as runPageSelectOption } from "./test_page_select_option";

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

fn workerDispatchEvent(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runPageDispatchEvent(19630, "/tmp/pw-cp-19630");
    res.ms = nowMs() - t0;
}

fn workerListeners(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runPageListeners(19631, "/tmp/pw-cp-19631");
    res.ms = nowMs() - t0;
}

fn workerSetContent(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runPageSetContent(19632, "/tmp/pw-cp-19632");
    res.ms = nowMs() - t0;
}

fn workerSelectOption(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runPageSelectOption(19633, "/tmp/pw-cp-19633");
    res.ms = nowMs() - t0;
}

pub fn main() {
    let r1: ThreadRes = ThreadRes{};
    let r2: ThreadRes = ThreadRes{};
    let r3: ThreadRes = ThreadRes{};
    let r4: ThreadRes = ThreadRes{};

    const p0: i64 = nowMs();
    const th1: std.Thread = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerDispatchEvent, .{&r1}) catch return;
    const th2: std.Thread = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerListeners, .{&r2}) catch return;
    const th3: std.Thread = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerSetContent, .{&r3}) catch return;
    const th4: std.Thread = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerSelectOption, .{&r4}) catch return;
    th1.join();
    th2.join();
    th3.join();
    th4.join();
    const par_ms: i64 = nowMs() - p0;
    const peak_rss_kb: u64 = readVmHwmKb();

    std.debug.print(
        "\n=== PW BATCH6 PARALLEL (x4) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n",
        .{ par_ms, peak_rss_kb, @as(f64, @floatFromInt(peak_rss_kb)) / 1024.0 },
    );
    std.debug.print(
        "  page_dispatchevent={any}({d}ms) page_listeners={any}({d}ms) page_set_content={any}({d}ms) page_select_option={any}({d}ms)\n",
        .{ r1.ok, r1.ms, r2.ok, r2.ms, r3.ok, r3.ms, r4.ok, r4.ms },
    );
}
