import { runNetworkSuite } from "./test_network.cp";
import { runPageSuite } from "./test_page.cp";
import { runRequestInterceptionSuite } from "./test_request_interception.cp";
import { runScreenshotSuite } from "./test_screenshot.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn open(path: [*:0]const u8, flags: i32): i32;
    fn read(fd: i32, buf: *u8!, count: usize): isize;
    fn close(fd: i32): i32;
    fn getenv(name: [*:0]const u8): ([*:0]const u8)?;
}

pub struct BenchResult {
    passed: u32 = 0,
    failed: u32 = 0,
    elapsed_ms: i64 = 0,
    ran: bool = false,
}

pub struct WorkerArg {
    out: *BenchResult! = undefined,
    case_filter: []const u8 = "",
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn readVmHwm(out_buf: []u8): []const u8 {
    const fd = open("/proc/self/status", 0);
    if (fd < 0) return "unknown";
    defer * = close(fd);
    let fbuf: [4096]u8 = undefined;
    const n_raw = unsafe { read(fd, &fbuf[0], fbuf.len) };
    if (n_raw <= 0) return "unknown";
    const content = fbuf[0..@as(usize, @intCast(n_raw))];
    if (idx := std.mem.indexOf(u8, content, "VmHWM:")) {
        let pos = idx + 6;
        while (pos < content.len && (content[pos] == ' ' || content[pos] == '\t')) : (pos += 1) {}
        const start = pos;
        while (pos < content.len && content[pos] != '\n') : (pos += 1) {}
        const len = if (pos - start <= out_buf.len) pos - start else out_buf.len;
        @memcpy(out_buf[0..len], content[start..start + len]);
        return out_buf[0..len];
    }
    return "unknown";
}

fn workerNetwork(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runNetworkSuite(19830, 19835, "/tmp/pptr-cp-19830", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerPage(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runPageSuite(19831, 19836, "/tmp/pptr-cp-19831", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerRequestInterception(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runRequestInterceptionSuite(19832, 19837, "/tmp/pptr-cp-19832", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerScreenshot(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runScreenshotSuite(19833, 19838, "/tmp/pptr-cp-19833", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn suiteEnabled(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn parseCmdlineArgs(cmd_buf: []u8, suite_filter: *[]const u8, case_filter: *[]const u8) {
    const fd = open("/proc/self/cmdline", 0);
    if (fd < 0) return;
    defer * = close(fd);
    const n_raw = unsafe { read(fd, &cmd_buf[0], cmd_buf.len) };
    if (n_raw <= 0) return;
    const data = cmd_buf[0..@as(usize, @intCast(n_raw))];
    let pos: usize = 0;
    let idx: usize = 0;
    while (pos < data.len) {
        let end = pos;
        while (end < data.len && data[end] != 0) : (end += 1) {}
        const arg = data[pos..end];
        if (idx > 0) {
            if (std.mem.startsWith(u8, arg, "--suite=")) {
                suite_filter.* = arg[8..];
            } else if (std.mem.startsWith(u8, arg, "--case=")) {
                case_filter.* = arg[7..];
            }
        }
        pos = end + 1;
        idx += 1;
    }
}

pub fn main() {
    let suite_filter: []const u8 = "";
    let case_filter: []const u8 = "";
    if (p := getenv("PPTR_SUITE")) suite_filter = std.mem.span(p);
    if (p := getenv("PPTR_CASE")) case_filter = std.mem.span(p);

    let cmd_buf: [4096]u8 = undefined;
    parseCmdlineArgs(&cmd_buf, *suite_filter, *case_filter);

    let r_net = BenchResult{};
    let r_page = BenchResult{};
    let r_ri = BenchResult{};
    let r_ss = BenchResult{};

    let t_net: std.Thread? = null;
    let t_page: std.Thread? = null;
    let t_ri: std.Thread? = null;
    let t_ss: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "network")) {
        t_net = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerNetwork, .{WorkerArg{
            out: unsafe { &r_net },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "page")) {
        t_page = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerPage, .{WorkerArg{
            out: unsafe { &r_page },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "requestinterception")) {
        t_ri = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerRequestInterception, .{WorkerArg{
            out: unsafe { &r_ri },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "screenshot")) {
        t_ss = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerScreenshot, .{WorkerArg{
            out: unsafe { &r_ss },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_net) th.join();
    if (th := t_page) th.join();
    if (th := t_ri) th.join();
    if (th := t_ss) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_net.passed + r_page.passed + r_ri.passed + r_ss.passed;
    const total_fail = r_net.failed + r_page.failed + r_ri.failed + r_ss.failed;

    std.debug.print(
        "=== Suite H Parallel (4x std.Thread, 32MB stack, ports 19830..19838) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  network             : {d}P/{d}F ({d}ms)\n" ++
        "  page                : {d}P/{d}F ({d}ms)\n" ++
        "  requestinterception : {d}P/{d}F ({d}ms)\n" ++
        "  screenshot          : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_net.passed, r_net.failed, r_net.elapsed_ms,
            r_page.passed, r_page.failed, r_page.elapsed_ms,
            r_ri.passed, r_ri.failed, r_ri.elapsed_ms,
            r_ss.passed, r_ss.failed, r_ss.elapsed_ms,
        },
    );
}
