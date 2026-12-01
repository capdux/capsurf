import {
    Puppeteer,
    Browser,
    Page,
    Keyboard,
    ElementHandle,
    LaunchOptions,
    GoToOptions,
    TypeOptions,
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
        std.debug.print("[keyboard] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runKeyboardSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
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
    const ta_url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/input/textarea.html", .{http_port}) catch "";

    // 1. should type into a textarea
    if (matchCase(case_filter, "type into a textarea")) {
        let ok = false;
        if (ta_url.len > 0 && (page.goto(ta_url, GoToOptions{}) catch null) != null) {
            if ((page.focus("#ta") catch null) != null) {
                if ((page.keyboard().typeText("Type in this text!", TypeOptions{}) catch null) != null) {
                    let ebuf: [256]u8 = undefined;
                    const ev = page.evaluate("document.getElementById('ta').value", &ebuf) catch EvaluateResult{};
                    if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "Type in this text!")) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "1. should type into a textarea", *passed, *failed);
    }

    // 2. should move with the arrow keys
    if (matchCase(case_filter, "arrow keys")) {
        let ok = false;
        if ((page.setContent("<html><body><textarea id='ta'></textarea><script>window.__keys=[];document.getElementById('ta').addEventListener('keydown',e=>window.__keys.push(e.key));</script></body></html>") catch null) != null) {
            if ((page.focus("#ta") catch null) != null) {
                * = page.keyboard().typeText("Hi!", TypeOptions{}) catch {};
                * = page.keyboard().press("ArrowLeft", TypeOptions{}) catch {};
                * = page.keyboard().press("ArrowRight", TypeOptions{}) catch {};
                let ebuf: [256]u8 = undefined;
                const ev = page.evaluate("window.__keys.join(',')", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.indexOf(u8, ev.value_json, "ArrowLeft,ArrowRight") != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "2. should move with the arrow keys", *passed, *failed);
    }

    // 3. should send a character with ElementHandle.press
    if (matchCase(case_filter, "ElementHandle.press")) {
        let ok = false;
        if ((page.setContent("<html><body><textarea id='ta'></textarea></body></html>") catch null) != null) {
            const ta_opt = page.querySelector("#ta") catch null;
            if (ta_opt != null) {
                let h = ta_opt.?;
                if ((h.press("a", TypeOptions{}) catch null) != null) {
                    let ebuf: [256]u8 = undefined;
                    const ev = page.evaluate("document.getElementById('ta').value", &ebuf) catch EvaluateResult{};
                    if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "a")) {
                        ok = true;
                    }
                }
                h.dispose() catch {};
            }
        }
        checkCase(ok, "3. should send a character with ElementHandle.press", *passed, *failed);
    }

    // 4. should send a character with sendCharacter
    if (matchCase(case_filter, "sendCharacter")) {
        let ok = false;
        if ((page.setContent("<html><body><textarea id='ta'></textarea></body></html>") catch null) != null) {
            if ((page.focus("#ta") catch null) != null) {
                if ((page.keyboard().sendCharacter("嗨") catch null) != null) {
                    let ebuf: [256]u8 = undefined;
                    const ev = page.evaluate("document.getElementById('ta').value", &ebuf) catch EvaluateResult{};
                    if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "嗨")) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "4. should send a character with sendCharacter", *passed, *failed);
    }

    // 5. should report modifiers (Shift, Control, Alt, Meta)
    if (matchCase(case_filter, "modifiers")) {
        let ok = false;
        if ((page.setContent("<html><body><input id='inp' /><script>window.__mods='';document.getElementById('inp').addEventListener('keydown',e=>{window.__mods=`${e.shiftKey},${e.ctrlKey},${e.altKey},${e.metaKey}`;});</script></body></html>") catch null) != null) {
            if ((page.focus("#inp") catch null) != null) {
                * = page.keyboard().down("Shift") catch {};
                * = page.keyboard().down("Control") catch {};
                * = page.keyboard().down("Alt") catch {};
                * = page.keyboard().down("Meta") catch {};
                * = page.keyboard().press("a", TypeOptions{}) catch {};
                * = page.keyboard().up("Meta") catch {};
                * = page.keyboard().up("Alt") catch {};
                * = page.keyboard().up("Control") catch {};
                * = page.keyboard().up("Shift") catch {};
                let ebuf: [256]u8 = undefined;
                const ev = page.evaluate("window.__mods", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "true,true,true,true")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "5. should report modifiers", *passed, *failed);
    }

    // 6. should send proper codes while typing
    if (matchCase(case_filter, "proper codes")) {
        let ok = false;
        if ((page.setContent("<html><body><input id='inp' /><script>window.__codes=[];document.getElementById('inp').addEventListener('keydown',e=>window.__codes.push(e.key+':'+e.code));</script></body></html>") catch null) != null) {
            if ((page.focus("#inp") catch null) != null) {
                * = page.keyboard().typeText("1a", TypeOptions{}) catch {};
                let ebuf: [256]u8 = undefined;
                const ev = page.evaluate("window.__codes.join(',')", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "1:Digit1,a:KeyA")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "6. should send proper codes while typing", *passed, *failed);
    }

    // 7. should not type canceled events
    if (matchCase(case_filter, "canceled events")) {
        let ok = false;
        if ((page.setContent("<html><body><textarea id='ta'></textarea><script>document.getElementById('ta').addEventListener('keydown',e=>e.preventDefault());</script></body></html>") catch null) != null) {
            if ((page.focus("#ta") catch null) != null) {
                * = page.keyboard().typeText("abc", TypeOptions{}) catch {};
                let ebuf: [256]u8 = undefined;
                const ev = page.evaluate("document.getElementById('ta').value", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && ev.value_json.len == 0) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "7. should not type canceled events", *passed, *failed);
    }

    // 8. should press the meta key
    if (matchCase(case_filter, "meta key")) {
        let ok = false;
        if ((page.setContent("<html><body><input id='inp' /><script>window.__meta='';document.getElementById('inp').addEventListener('keydown',e=>{window.__meta=e.key+':'+e.code;});</script></body></html>") catch null) != null) {
            if ((page.focus("#inp") catch null) != null) {
                * = page.keyboard().press("Meta", TypeOptions{}) catch {};
                let ebuf: [256]u8 = undefined;
                const ev = page.evaluate("window.__meta", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.indexOf(u8, ev.value_json, "Meta:") != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "8. should press the meta key", *passed, *failed);
    }

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    const res = runKeyboardSuite(19702, 19707, "/tmp/pptr-cp-19702", "");
    std.debug.print("[test_keyboard] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
    if (res.failed != 0) std.process.exit(1);
}
