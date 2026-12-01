import { runAccessibilitySuite, SuiteResult as AccessibilityResult } from "./test_accessibility.cp";
import { runBrowserSuite, SuiteResult as BrowserResult } from "./test_browser.cp";
import { runInputSuite, SuiteResult as InputResult } from "./test_input.cp";
import { runEmulationSuite, SuiteResult as EmulationResult } from "./test_emulation.cp";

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

fn workerAccessibility(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runAccessibilitySuite(19720, 19725, "/tmp/pptr-cp-19720", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerBrowser(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runBrowserSuite(19721, 19726, "/tmp/pptr-cp-19721", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerInput(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runInputSuite(19722, 19727, "/tmp/pptr-cp-19722", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerEmulation(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runEmulationSuite(19723, 19728, "/tmp/pptr-cp-19723", arg.case_filter);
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

    let r_acc = BenchResult{};
    let r_brw = BenchResult{};
    let r_inp = BenchResult{};
    let r_emu = BenchResult{};

    let t_acc: std.Thread? = null;
    let t_brw: std.Thread? = null;
    let t_inp: std.Thread? = null;
    let t_emu: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "accessibility")) {
        t_acc = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerAccessibility, .{WorkerArg{
            out: unsafe { &r_acc },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "browser")) {
        t_brw = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerBrowser, .{WorkerArg{
            out: unsafe { &r_brw },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "input")) {
        t_inp = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerInput, .{WorkerArg{
            out: unsafe { &r_inp },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "emulation")) {
        t_emu = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerEmulation, .{WorkerArg{
            out: unsafe { &r_emu },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_acc) th.join();
    if (th := t_brw) th.join();
    if (th := t_inp) th.join();
    if (th := t_emu) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_acc.passed + r_brw.passed + r_inp.passed + r_emu.passed;
    const total_fail = r_acc.failed + r_brw.failed + r_inp.failed + r_emu.failed;

    std.debug.print(
        "=== Suite E Parallel (4x std.Thread, 32MB stack, ports 19720..19728) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  accessibility : {d}P/{d}F ({d}ms)\n" ++
        "  browser       : {d}P/{d}F ({d}ms)\n" ++
        "  input         : {d}P/{d}F ({d}ms)\n" ++
        "  emulation     : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_acc.passed, r_acc.failed, r_acc.elapsed_ms,
            r_brw.passed, r_brw.failed, r_brw.elapsed_ms,
            r_inp.passed, r_inp.failed, r_inp.elapsed_ms,
            r_emu.passed, r_emu.failed, r_emu.elapsed_ms,
        },
    );
}
