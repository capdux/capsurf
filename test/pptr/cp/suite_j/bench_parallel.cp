import { runLocatorClickSuite } from "./test_locator_click.cp";
import { runLocatorFillHoverSuite } from "./test_locator_fill_hover.cp";
import { runLocatorFilterWaitSuite } from "./test_locator_filter_wait.cp";
import { runLocatorScrollMiscSuite } from "./test_locator_scroll_misc.cp";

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

fn workerClick(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runLocatorClickSuite(19920, 19925, "/tmp/pptr-cp-19920", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerFillHover(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runLocatorFillHoverSuite(19921, 19926, "/tmp/pptr-cp-19921", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerFilterWait(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runLocatorFilterWaitSuite(19922, 19927, "/tmp/pptr-cp-19922", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerScrollMisc(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runLocatorScrollMiscSuite(19923, 19928, "/tmp/pptr-cp-19923", arg.case_filter);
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

    let r_click = BenchResult{};
    let r_fill = BenchResult{};
    let r_flt = BenchResult{};
    let r_scr = BenchResult{};

    let t_click: std.Thread? = null;
    let t_fill: std.Thread? = null;
    let t_flt: std.Thread? = null;
    let t_scr: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "click")) {
        t_click = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerClick, .{WorkerArg{
            out: unsafe { &r_click },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "fill_hover")) {
        t_fill = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerFillHover, .{WorkerArg{
            out: unsafe { &r_fill },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "filter_wait")) {
        t_flt = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerFilterWait, .{WorkerArg{
            out: unsafe { &r_flt },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "scroll_misc")) {
        t_scr = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerScrollMisc, .{WorkerArg{
            out: unsafe { &r_scr },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_click) th.join();
    if (th := t_fill) th.join();
    if (th := t_flt) th.join();
    if (th := t_scr) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_click.passed + r_fill.passed + r_flt.passed + r_scr.passed;
    const total_fail = r_click.failed + r_fill.failed + r_flt.failed + r_scr.failed;

    std.debug.print(
        "=== Suite J Parallel (4x std.Thread, 32MB stack, ports 19920..19928) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  locator_click       : {d}P/{d}F ({d}ms)\n" ++
        "  locator_fill_hover  : {d}P/{d}F ({d}ms)\n" ++
        "  locator_filter_wait : {d}P/{d}F ({d}ms)\n" ++
        "  locator_scroll_misc : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_click.passed, r_click.failed, r_click.elapsed_ms,
            r_fill.passed, r_fill.failed, r_fill.elapsed_ms,
            r_flt.passed, r_flt.failed, r_flt.elapsed_ms,
            r_scr.passed, r_scr.failed, r_scr.elapsed_ms,
        },
    );
}
