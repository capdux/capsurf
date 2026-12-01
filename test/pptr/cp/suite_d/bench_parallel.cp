import { runDialogSuite, SuiteResult as DialogResult } from "./test_dialog.cp";
import { runCookiesSuite, SuiteResult as CookiesResult } from "./test_cookies.cp";
import { runKeyboardSuite, SuiteResult as KeyboardResult } from "./test_keyboard.cp";
import { runMouseSuite, SuiteResult as MouseResult } from "./test_mouse.cp";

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

fn workerDialog(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runDialogSuite(19700, 19705, "/tmp/pptr-cp-19700", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerCookies(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runCookiesSuite(19701, 19706, "/tmp/pptr-cp-19701", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerKeyboard(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runKeyboardSuite(19702, 19707, "/tmp/pptr-cp-19702", arg.case_filter);
    unsafe {
        arg.out.* = BenchResult{
            passed: r.passed,
            failed: r.failed,
            elapsed_ms: nowMs() - t0,
            ran: true,
        };
    }
}

fn workerMouse(arg: WorkerArg) {
    const t0 = nowMs();
    const r = runMouseSuite(19703, 19708, "/tmp/pptr-cp-19703", arg.case_filter);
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

    let r_dlg = BenchResult{};
    let r_cok = BenchResult{};
    let r_kbd = BenchResult{};
    let r_mos = BenchResult{};

    let t_dlg: std.Thread? = null;
    let t_cok: std.Thread? = null;
    let t_kbd: std.Thread? = null;
    let t_mos: std.Thread? = null;

    const par_t0 = nowMs();

    if (suiteEnabled(suite_filter, "dialog")) {
        t_dlg = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerDialog, .{WorkerArg{
            out: unsafe { &r_dlg },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "cookies")) {
        t_cok = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerCookies, .{WorkerArg{
            out: unsafe { &r_cok },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "keyboard")) {
        t_kbd = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerKeyboard, .{WorkerArg{
            out: unsafe { &r_kbd },
            case_filter: case_filter,
        }}) catch null;
    }
    if (suiteEnabled(suite_filter, "mouse")) {
        t_mos = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerMouse, .{WorkerArg{
            out: unsafe { &r_mos },
            case_filter: case_filter,
        }}) catch null;
    }

    if (th := t_dlg) th.join();
    if (th := t_cok) th.join();
    if (th := t_kbd) th.join();
    if (th := t_mos) th.join();

    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = r_dlg.passed + r_cok.passed + r_kbd.passed + r_mos.passed;
    const total_fail = r_dlg.failed + r_cok.failed + r_kbd.failed + r_mos.failed;

    std.debug.print(
        "=== Suite D Parallel (4x std.Thread, 32MB stack, ports 19700..19708) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  dialog   : {d}P/{d}F ({d}ms)\n" ++
        "  cookies  : {d}P/{d}F ({d}ms)\n" ++
        "  keyboard : {d}P/{d}F ({d}ms)\n" ++
        "  mouse    : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            r_dlg.passed, r_dlg.failed, r_dlg.elapsed_ms,
            r_cok.passed, r_cok.failed, r_cok.elapsed_ms,
            r_kbd.passed, r_kbd.failed, r_kbd.elapsed_ms,
            r_mos.passed, r_mos.failed, r_mos.elapsed_ms,
        },
    );
}
