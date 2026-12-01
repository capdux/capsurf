import { runAriaQueryHandlerSuite } from "./test_ariaqueryhandler.cp";
import { runAutofillSuite } from "./test_autofill.cp";
import { runCoverageSuite } from "./test_coverage.cp";
import { runIdleOverrideSuite } from "./test_idle_override.cp";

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

fn workerAria(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runAriaQueryHandlerSuite(19850, 19855, "/tmp/pptr-cp-19850", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerAutofill(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runAutofillSuite(19851, 19856, "/tmp/pptr-cp-19851", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerCoverage(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runCoverageSuite(19852, 19857, "/tmp/pptr-cp-19852", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerIdleOverride(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runIdleOverrideSuite(19853, 19858, "/tmp/pptr-cp-19853", arg.case_filter);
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

    let r_aria = BenchResult{};
    let r_auto = BenchResult{};
    let r_cov = BenchResult{};
    let r_idle = BenchResult{};

    let t_aria: std.Thread? = null;
    let t_auto: std.Thread? = null;
    let t_cov: std.Thread? = null;
    let t_idle: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "ariaqueryhandler")) {
        t_aria = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerAria, .{WorkerArg{
            out: unsafe { &r_aria },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "autofill")) {
        t_auto = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerAutofill, .{WorkerArg{
            out: unsafe { &r_auto },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "coverage")) {
        t_cov = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerCoverage, .{WorkerArg{
            out: unsafe { &r_cov },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "idle_override")) {
        t_idle = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerIdleOverride, .{WorkerArg{
            out: unsafe { &r_idle },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_aria) th.join();
    if (th := t_auto) th.join();
    if (th := t_cov) th.join();
    if (th := t_idle) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_aria.passed + r_auto.passed + r_cov.passed + r_idle.passed;
    const total_fail = r_aria.failed + r_auto.failed + r_cov.failed + r_idle.failed;

    std.debug.print(
        "=== Suite I Parallel (4x std.Thread, 32MB stack, ports 19850..19858) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  ariaqueryhandler    : {d}P/{d}F ({d}ms)\n" ++
        "  autofill            : {d}P/{d}F ({d}ms)\n" ++
        "  coverage            : {d}P/{d}F ({d}ms)\n" ++
        "  idle_override       : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_aria.passed, r_aria.failed, r_aria.elapsed_ms,
            r_auto.passed, r_auto.failed, r_auto.elapsed_ms,
            r_cov.passed, r_cov.failed, r_cov.elapsed_ms,
            r_idle.passed, r_idle.failed, r_idle.elapsed_ms,
        },
    );
}
