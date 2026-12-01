import {
    Puppeteer,
    Browser,
    Page,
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
        std.debug.print("[dragAndDrop] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runDragAndDropSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 3 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 3 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 3 };

    // 1. page.setDragInterception(true/false)
    if (matchCase(case_filter, "setDragInterception")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/input/drag-and-drop.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            if ((page.setDragInterception(true) catch null) != null) {
                if ((page.setDragInterception(false) catch null) != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "1. page.setDragInterception enable and disable", *passed, *failed);
    }

    // 2. should drop using mouse
    if (matchCase(case_filter, "drop using mouse")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/input/drag-and-drop.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            let drag_opt = page.querySelector("#drag") catch null;
            let drop_opt = page.querySelector("#drop") catch null;
            if (*draggable := drag_opt) {
                if (*dropzone := drop_opt) {
                    if ((draggable.hover() catch null) != null) {
                        if ((page.mouse().down(ClickOptions{}) catch null) != null) {
                            if ((dropzone.hover() catch null) != null) {
                                let ebuf1: [128]u8 = undefined;
                                const ev1 = page.evaluate("document.getElementById('drag-state').innerHTML", &ebuf1) catch EvaluateResult{};
                                if ((page.mouse().up(ClickOptions{}) catch null) != null) {
                                    let ebuf2: [128]u8 = undefined;
                                    const ev2 = page.evaluate("document.getElementById('drag-state').innerHTML", &ebuf2) catch EvaluateResult{};
                                    if (!ev1.has_exception && !ev2.has_exception &&
                                        std.mem.indexOf(u8, ev1.value_json, "123") != null &&
                                        std.mem.indexOf(u8, ev2.value_json, "1234") != null)
                                    {
                                        ok = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(ok, "2. should drop using mouse", *passed, *failed);
    }

    // 3. should release the mouse button cleanly
    if (matchCase(case_filter, "release the mouse")) {
        let ok = false;
        const html =
            "<div id=\"drag\">drag me</div><div id=\"drop\">drop here</div>" ++
            "<script>" ++
            "let rerendered=false;" ++
            "document.addEventListener('mousemove',()=>{" ++
            "if(rerendered)return;rerendered=true;" ++
            "const d=document.getElementById('drag');d.replaceWith(d.cloneNode(true));" ++
            "});" ++
            "</script>";
        if ((page.setContent(html) catch null) != null) {
            let drag_opt = page.querySelector("#drag") catch null;
            if (*draggable := drag_opt) {
                * = draggable.hover() catch {};
                * = page.mouse().down(ClickOptions{}) catch {};
                * = page.mouse().move(20.0, 20.0) catch {};
                * = page.mouse().up(ClickOptions{}) catch {};
                let ebuf: [128]u8 = undefined;
                * = page.evaluate(
                    "globalThis.buttons=undefined;document.addEventListener('mousemove',e=>{globalThis.buttons=e.buttons;},{once:true});",
                    &ebuf,
                ) catch EvaluateResult{};
                * = page.mouse().move(30.0, 30.0) catch {};
                let ebuf2: [128]u8 = undefined;
                const ev = page.evaluate("globalThis.buttons", &ebuf2) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.indexOf(u8, ev.value_json, "0") != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "3. should release mouse button after rerender", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
