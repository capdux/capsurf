import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    PdfOptions,
    GeolocationOptions,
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
        std.debug.print("[page] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runPageSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 14 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 14 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 14 };

    let url_buf1: [128]u8 = undefined;
    let url_buf2: [128]u8 = undefined;
    let url_buf3: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&url_buf1, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "http://127.0.0.1:19836/empty.html";
    const title_url = std.fmt.bufPrint(&url_buf2, "http://127.0.0.1:{d}/title.html", .{http_port}) catch "http://127.0.0.1:19836/title.html";
    const script_url = std.fmt.bufPrint(&url_buf3, "http://127.0.0.1:{d}/script.js", .{http_port}) catch "http://127.0.0.1:19836/script.js";

    let tbuf: [256]u8 = undefined;
    let cbuf: [4096]u8 = undefined;
    let ebuf: [512]u8 = undefined;

    // 1. Page.url should work
    if (matchCase(case_filter, "Page.url")) {
        page.goto(empty_url, GoToOptions{}) catch {};
        const ok = std.mem.indexOf(u8, page.url(), "/empty.html") != null;
        checkCase(ok, "1. Page.url should work", *passed, *failed);
    }

    // 2. Page.title should return the page title
    if (matchCase(case_filter, "Page.title")) {
        page.goto(title_url, GoToOptions{}) catch {};
        const t = page.title(&tbuf) catch "";
        const ok = std.mem.eql(u8, t, "Woof-Woof");
        checkCase(ok, "2. Page.title should return the page title", *passed, *failed);
    }

    // 3. Page.setContent & Page.content
    if (matchCase(case_filter, "setContent")) {
        page.setContent("<h1>SetContentOK</h1>") catch {};
        const html = page.content(&cbuf) catch "";
        const ok = std.mem.indexOf(u8, html, "SetContentOK") != null;
        checkCase(ok, "3. Page.setContent updates Page.content", *passed, *failed);
    }

    // 4. Page.reload, goBack, goForward
    if (matchCase(case_filter, "navigation")) {
        page.goto(empty_url, GoToOptions{}) catch {};
        page.goto(title_url, GoToOptions{}) catch {};
        page.goBack() catch {};
        const back_ok = std.mem.indexOf(u8, page.url(), "/empty.html") != null;
        page.goForward() catch {};
        const fwd_ok = std.mem.indexOf(u8, page.url(), "/title.html") != null;
        page.reload(false) catch {};
        const rel_ok = std.mem.indexOf(u8, page.url(), "/title.html") != null;
        checkCase(back_ok && fwd_ok && rel_ok, "4. Page.goBack/goForward/reload navigation", *passed, *failed);
    }

    // 5. Page.setJavaScriptEnabled
    if (matchCase(case_filter, "setJavaScriptEnabled")) {
        let ok = false;
        page.setJavaScriptEnabled(false) catch {};
        const disabled = !page.isJavaScriptEnabled();
        page.setContent("<script>window.__js_ran = true;</script>") catch {};
        page.setJavaScriptEnabled(true) catch {};
        const enabled = page.isJavaScriptEnabled();
        const r = page.evaluate("Boolean(window.__js_ran)", &ebuf) catch EvaluateResult{};
        if (disabled && enabled && std.mem.eql(u8, r.value_json, "false")) {
            ok = true;
        }
        checkCase(ok, "5. Page.setJavaScriptEnabled disables inline scripts", *passed, *failed);
    }

    // 6. Page.setGeolocation
    if (matchCase(case_filter, "setGeolocation")) {
        let ok = false;
        page.goto(empty_url, GoToOptions{}) catch {};
        page.setGeolocation(GeolocationOptions{ latitude: 37.7749, longitude: -122.4194, accuracy: 10.0 }) catch {};
        const r = page.evaluate(
            "new Promise(res => navigator.geolocation.getCurrentPosition(p => res(p.coords.latitude + ',' + p.coords.longitude), err => res('err')))",
            &ebuf,
        ) catch EvaluateResult{};
        if (std.mem.indexOf(u8, r.value_json, "37.7749") != null) {
            ok = true;
        }
        checkCase(ok, "6. Page.setGeolocation overrides navigator.geolocation", *passed, *failed);
    }

    // 7. Page.metrics
    if (matchCase(case_filter, "Page.metrics")) {
        let ok = false;
        const m = page.metrics() catch null;
        if (met := m) {
            if (met.documents >= 0 && met.frames >= 0) ok = true;
        }
        checkCase(ok, "7. Page.metrics returns PageMetrics", *passed, *failed);
    }

    // 8. Page.addScriptTag & Page.addStyleTag
    if (matchCase(case_filter, "addScriptTag")) {
        page.goto(empty_url, GoToOptions{}) catch {};
        page.addScriptTag(script_url, true) catch {};
        page.addScriptTag("window.__inline_script = 123;", false) catch {};
        page.addStyleTag("body { color: rgb(1, 2, 3); }", false) catch {};
        let ebuf1: [64]u8 = undefined;
        let ebuf2: [64]u8 = undefined;
        const r1 = page.evaluate("window.__loaded_script === true && window.__inline_script === 123", &ebuf1) catch EvaluateResult{};
        const r2 = page.evaluate("getComputedStyle(document.body).color", &ebuf2) catch EvaluateResult{};
        const ok = (std.mem.eql(u8, r1.value_json, "true") && std.mem.indexOf(u8, r2.value_json, "1, 2, 3") != null);
        checkCase(ok, "8. Page.addScriptTag & addStyleTag", *passed, *failed);
    }

    // 9. Page.exposeFunction & removeExposedFunction
    if (matchCase(case_filter, "exposeFunction")) {
        page.goto(empty_url, GoToOptions{}) catch {};
        page.exposeFunction("computeDouble") catch {};
        let ebuf1: [64]u8 = undefined;
        let ebuf2: [64]u8 = undefined;
        const r1 = page.evaluate("typeof window.computeDouble", &ebuf1) catch EvaluateResult{};
        page.removeExposedFunction("computeDouble") catch {};
        const r2 = page.evaluate("typeof window.computeDouble", &ebuf2) catch EvaluateResult{};
        const ok = (std.mem.indexOf(u8, r1.value_json, "function") != null && std.mem.indexOf(u8, r2.value_json, "undefined") != null);
        checkCase(ok, "9. Page.exposeFunction & removeExposedFunction", *passed, *failed);
    }

    // 10. Page.select
    if (matchCase(case_filter, "Page.select")) {
        page.setContent("<select id='sel'><option value='a'>A</option><option value='b'>B</option></select>") catch {};
        let vals: [1][]const u8 = [ "b" ];
        let out_vals: [256]u8 = undefined;
        const selected = page.select("#sel", &vals, &out_vals) catch "";
        const r = page.evaluate("document.querySelector('#sel').value", &ebuf) catch EvaluateResult{};
        const ok = (std.mem.indexOf(u8, selected, "b") != null && std.mem.eql(u8, r.value_json, "b"));
        checkCase(ok, "10. Page.select selects option value", *passed, *failed);
    }

    // 11. Page.pdf
    if (matchCase(case_filter, "Page.pdf")) {
        let ok = false;
        let pbuf = alloc.alloc(u8, 256 * 1024) catch return SuiteResult{ passed: passed, failed: failed + 1 };
        defer alloc.free(pbuf);
        const pdf_data = page.pdf(PdfOptions{}, pbuf) catch "";
        if (pdf_data.len >= 32 && std.mem.startsWith(u8, pdf_data, "JVBERi0")) {
            ok = true;
        }
        checkCase(ok, "11. Page.pdf generates valid base64 PDF", *passed, *failed);
    }

    // 12. Page.bringToFront & mainFrame
    if (matchCase(case_filter, "bringToFront")) {
        let bf_ok = true;
        page.bringToFront() catch { bf_ok = false; };
        const mf = page.mainFrame();
        const ok = (bf_ok && mf.frame_id.len > 0);
        checkCase(ok, "12. Page.bringToFront & mainFrame", *passed, *failed);
    }

    // 13. Page.close sets closed state & rejects evaluate
    if (matchCase(case_filter, "Page.close")) {
        let ok = false;
        const p2 = browser.newPage() catch null;
        if (*pg2 := p2) {
            pg2.close() catch {};
            const closed = pg2.isClosed();
            let threw = false;
            * = pg2.evaluate("1+1", &ebuf) catch {
                threw = true;
            };
            ok = (closed && threw);
        }
        checkCase(ok, "13. Page.close sets isClosed() and rejects evaluate", *passed, *failed);
    }

    // 14. Page.evaluateOnNewDocument
    if (matchCase(case_filter, "evaluateOnNewDocument")) {
        page.evaluateOnNewDocument("window.__on_new_doc = 99;") catch {};
        page.goto(empty_url, GoToOptions{}) catch {};
        const r = page.evaluate("window.__on_new_doc", &ebuf) catch EvaluateResult{};
        const ok = std.mem.eql(u8, r.value_json, "99");
        checkCase(ok, "14. Page.evaluateOnNewDocument runs on navigation", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
