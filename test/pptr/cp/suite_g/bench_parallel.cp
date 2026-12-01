import { runAcceptInsecureCertsSuite, SuiteResult as AcceptInsecureCertsResult } from "./test_accept_insecure_certs.cp";
import { runDefaultBrowserContextSuite, SuiteResult as DefaultBrowserContextResult } from "./test_default_browser_context.cp";
import { runDragAndDropSuite, SuiteResult as DragAndDropResult } from "./test_drag_and_drop.cp";
import { runDownloadSuite, SuiteResult as DownloadResult } from "./test_download.cp";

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

fn workerAcceptInsecureCerts(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runAcceptInsecureCertsSuite(19820, 19825, "/tmp/pptr-cp-19820", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerDefaultBrowserContext(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runDefaultBrowserContextSuite(19821, 19826, "/tmp/pptr-cp-19821", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerDragAndDrop(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runDragAndDropSuite(19822, 19827, "/tmp/pptr-cp-19822", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerDownload(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runDownloadSuite(19823, 19828, "/tmp/pptr-cp-19823", arg.case_filter);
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

    let r_aic = BenchResult{};
    let r_dbc = BenchResult{};
    let r_dnd = BenchResult{};
    let r_dnl = BenchResult{};

    let t_aic: std.Thread? = null;
    let t_dbc: std.Thread? = null;
    let t_dnd: std.Thread? = null;
    let t_dnl: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "acceptInsecureCerts")) {
        t_aic = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerAcceptInsecureCerts, .{WorkerArg{
            out: unsafe { &r_aic },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "defaultbrowsercontext")) {
        t_dbc = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerDefaultBrowserContext, .{WorkerArg{
            out: unsafe { &r_dbc },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "drag-and-drop")) {
        t_dnd = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerDragAndDrop, .{WorkerArg{
            out: unsafe { &r_dnd },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "download")) {
        t_dnl = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerDownload, .{WorkerArg{
            out: unsafe { &r_dnl },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_aic) th.join();
    if (th := t_dbc) th.join();
    if (th := t_dnd) th.join();
    if (th := t_dnl) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_aic.passed + r_dbc.passed + r_dnd.passed + r_dnl.passed;
    const total_fail = r_aic.failed + r_dbc.failed + r_dnd.failed + r_dnl.failed;

    std.debug.print(
        "=== Suite G Parallel (4x std.Thread, 32MB stack, ports 19820..19828) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  acceptInsecureCerts   : {d}P/{d}F ({d}ms)\n" ++
        "  defaultbrowsercontext : {d}P/{d}F ({d}ms)\n" ++
        "  drag-and-drop         : {d}P/{d}F ({d}ms)\n" ++
        "  download              : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_aic.passed, r_aic.failed, r_aic.elapsed_ms,
            r_dbc.passed, r_dbc.failed, r_dbc.elapsed_ms,
            r_dnd.passed, r_dnd.failed, r_dnd.elapsed_ms,
            r_dnl.passed, r_dnl.failed, r_dnl.elapsed_ms,
        },
    );
}
