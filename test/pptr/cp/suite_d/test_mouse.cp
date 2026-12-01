import {
    Puppeteer,
    Browser,
    Page,
    Mouse,
    Keyboard,
    LaunchOptions,
    GoToOptions,
    ClickOptions,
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
        std.debug.print("[mouse] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runMouseSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 8 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 8 };

    let ubuf: [128]u8 = undefined;
    const mouse_url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/input/mouse.html", .{http_port}) catch "";

    // 1. should click the document
    if (matchCase(case_filter, "click the document")) {
        let ok = false;
        if (mouse_url.len > 0 && (page.goto(mouse_url, GoToOptions{}) catch null) != null) {
            let ebuf: [256]u8 = undefined;
            * = page.evaluate("window.__clk='';document.addEventListener('click',e=>{window.__clk=`${e.clientX},${e.clientY},${e.button}`;});", &ebuf) catch EvaluateResult{};
            if ((page.mouse().click(50.0, 60.0, ClickOptions{ button: "left", click_count: 1 }) catch null) != null) {
                const ev = page.evaluate("window.__clk", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "50,60,0")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "1. should click the document", *passed, *failed);
    }

    // 2. should trigger dblclick
    if (matchCase(case_filter, "dblclick")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0'><div id='t' style='width:200px;height:200px'>dbl</div><script>window.__dbl=0;document.getElementById('t').addEventListener('dblclick',()=>{window.__dbl++;});</script></body></html>") catch null) != null) {
            if ((page.mouse().dblclick(40.0, 40.0) catch null) != null) {
                let ebuf: [128]u8 = undefined;
                const ev = page.evaluate("window.__dbl", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "1")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "2. should trigger dblclick", *passed, *failed);
    }

    // 3. should move mouse and track coordinates
    if (matchCase(case_filter, "move")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0;width:400px;height:400px'><script>window.__mv='';document.addEventListener('mousemove',e=>{window.__mv=`${e.clientX},${e.clientY}`;});</script></body></html>") catch null) != null) {
            * = page.mouse().move(10.0, 20.0) catch {};
            * = page.mouse().move(80.0, 90.0) catch {};
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("window.__mv", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "80,90")) {
                ok = true;
            }
        }
        checkCase(ok, "3. should move mouse and track coordinates", *passed, *failed);
    }

    // 4. should handle down and up separately
    if (matchCase(case_filter, "down and up")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0;width:400px;height:400px'><script>window.__seq=[];document.addEventListener('mousedown',()=>window.__seq.push('down'));document.addEventListener('mouseup',()=>window.__seq.push('up'));</script></body></html>") catch null) != null) {
            * = page.mouse().move(30.0, 30.0) catch {};
            * = page.mouse().down(ClickOptions{ button: "left", click_count: 1 }) catch {};
            * = page.mouse().up(ClickOptions{ button: "left", click_count: 1 }) catch {};
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("window.__seq.join(',')", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "down,up")) {
                ok = true;
            }
        }
        checkCase(ok, "4. should handle down and up separately", *passed, *failed);
    }

    // 5. should trigger hover state (mouseover / mouseenter)
    if (matchCase(case_filter, "hover")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0'><div id='hov' style='width:120px;height:120px'>h</div><script>window.__hov=false;document.getElementById('hov').addEventListener('mouseover',()=>{window.__hov=true;});</script></body></html>") catch null) != null) {
            * = page.mouse().move(50.0, 50.0) catch {};
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("window.__hov", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "true")) {
                ok = true;
            }
        }
        checkCase(ok, "5. should trigger hover state", *passed, *failed);
    }

    // 6. should set modifier keys on click
    if (matchCase(case_filter, "modifier keys")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0;width:400px;height:400px'><script>window.__sh=false;document.addEventListener('click',e=>{window.__sh=e.shiftKey;});</script></body></html>") catch null) != null) {
            * = page.keyboard().down("Shift") catch {};
            * = page.mouse().click(25.0, 25.0, ClickOptions{ button: "left", click_count: 1 }) catch {};
            * = page.keyboard().up("Shift") catch {};
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("window.__sh", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "true")) {
                ok = true;
            }
        }
        checkCase(ok, "6. should set modifier keys on click", *passed, *failed);
    }

    // 7. should send mouse wheel events
    if (matchCase(case_filter, "wheel")) {
        let ok = false;
        if ((page.setContent("<html><body style='margin:0;width:400px;height:400px'><script>window.__wh=0;document.addEventListener('wheel',e=>{window.__wh=e.deltaY;});</script></body></html>") catch null) != null) {
            * = page.mouse().move(50.0, 50.0) catch {};
            if ((page.mouse().wheel(0.0, -100.0) catch null) != null) {
                let ebuf: [128]u8 = undefined;
                const ev = page.evaluate("window.__wh", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "-100")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "7. should send mouse wheel events", *passed, *failed);
    }

    // 8. should reset properly
    if (matchCase(case_filter, "reset")) {
        let ok = false;
        * = page.mouse().move(100.0, 100.0) catch {};
        * = page.mouse().down(ClickOptions{ button: "left", click_count: 1 }) catch {};
        * = page.mouse().reset() catch {};
        if (page.mouse().x == 0.0 && page.mouse().y == 0.0 && std.mem.eql(u8, page.mouse().button, "none")) {
            ok = true;
        }
        checkCase(ok, "8. should reset properly", *passed, *failed);
    }

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    const res = runMouseSuite(19703, 19708, "/tmp/pptr-cp-19703", "");
    std.debug.print("[test_mouse] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
    if (res.failed != 0) std.process.exit(1);
}
