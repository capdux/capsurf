import {
    Puppeteer,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[idle_override] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runIdleOverrideSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 1 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 1 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 1 };

    let url_buf: [128]u8 = undefined;
    const idle_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/idle-detector.html", .{http_port}) catch "";
    let ebuf: [512]u8 = undefined;

    // 1. changing idle state emulation causes change of the IdleDetector state
    if (matchCase(case_filter, "IdleDetector")) {
        let ok = true;
        browser.defaultBrowserContext().overridePermissions(idle_url, "[\"idle-detection\"]") catch {
            ok = false;
        };
        page.goto(idle_url, GoToOptions{}) catch {
            ok = false;
        };
        const init_res = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        let init_buf: [256]u8 = undefined;
        const init_len = if (init_res.value_json.len <= init_buf.len) init_res.value_json.len else init_buf.len;
        if (init_len > 0) @memcpy(init_buf[0..init_len], init_res.value_json[0..init_len]);
        const init_state = init_buf[0..init_len];

        page.emulateIdleState(false, false) catch { ok = false; };
        const s1 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s1.value_json, "\"Idle state: idle, locked.\"")) ok = false;

        page.emulateIdleState(true, false) catch { ok = false; };
        const s2 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s2.value_json, "\"Idle state: active, locked.\"")) ok = false;

        page.emulateIdleState(true, true) catch { ok = false; };
        const s3 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s3.value_json, "\"Idle state: active, unlocked.\"")) ok = false;

        page.emulateIdleState(false, true) catch { ok = false; };
        const s4 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s4.value_json, "\"Idle state: idle, unlocked.\"")) ok = false;

        page.clearIdleStateOverride() catch { ok = false; };
        const s5 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s5.value_json, init_state)) ok = false;

        page.emulateIdleState(false, false) catch { ok = false; };
        const s6 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s6.value_json, "\"Idle state: idle, locked.\"")) ok = false;

        page.clearIdleStateOverride() catch { ok = false; };
        const s7 = page.evaluate("document.querySelector('#state') ? document.querySelector('#state').innerText : ''", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, s7.value_json, init_state)) ok = false;

        checkCase(ok, "1. changing idle state emulation causes change of the IdleDetector state", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
