import { runBrowserContextSuite } from "./test_browsercontext.cp";
import { runBrowserContextCookiesSuite } from "./test_browsercontext_cookies.cp";
import { runConsoleSuite } from "./test_console.cp";
import { runConnectSuite } from "./test_connect.cp";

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

fn workerBrowserContext(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runBrowserContextSuite(19810, 19815, "/tmp/pptr-cp-19810", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerBrowserContextCookies(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runBrowserContextCookiesSuite(19811, 19816, "/tmp/pptr-cp-19811", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerConsole(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runConsoleSuite(19812, 19817, "/tmp/pptr-cp-19812", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerConnect(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runConnectSuite(19813, 19818, "/tmp/pptr-cp-19813", arg.case_filter);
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

    let r_bc = BenchResult{};
    let r_bcc = BenchResult{};
    let r_con = BenchResult{};
    let r_conn = BenchResult{};

    let t_bc: std.Thread? = null;
    let t_bcc: std.Thread? = null;
    let t_con: std.Thread? = null;
    let t_conn: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "browsercontext")) {
        t_bc = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerBrowserContext, .{WorkerArg{
            out: unsafe { &r_bc },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "cookies")) {
        t_bcc = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerBrowserContextCookies, .{WorkerArg{
            out: unsafe { &r_bcc },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "console")) {
        t_con = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerConsole, .{WorkerArg{
            out: unsafe { &r_con },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "connect")) {
        t_conn = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerConnect, .{WorkerArg{
            out: unsafe { &r_conn },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_bc) th.join();
    if (th := t_bcc) th.join();
    if (th := t_con) th.join();
    if (th := t_conn) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_bc.passed + r_bcc.passed + r_con.passed + r_conn.passed;
    const total_fail = r_bc.failed + r_bcc.failed + r_con.failed + r_conn.failed;

    std.debug.print(
        "=== Suite F Parallel (4x std.Thread, 32MB stack, ports 19810..19818) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  browsercontext         : {d}P/{d}F ({d}ms)\n" ++
        "  browsercontext-cookies : {d}P/{d}F ({d}ms)\n" ++
        "  console                : {d}P/{d}F ({d}ms)\n" ++
        "  connect                : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_bc.passed, r_bc.failed, r_bc.elapsed_ms,
            r_bcc.passed, r_bcc.failed, r_bcc.elapsed_ms,
            r_con.passed, r_con.failed, r_con.elapsed_ms,
            r_conn.passed, r_conn.failed, r_conn.elapsed_ms,
        },
    );
}
