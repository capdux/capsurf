import {
    Puppeteer,
    Page,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    JSCoverageOptions,
    CSSCoverageOptions,
    CoverageReport,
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
        std.debug.print("[coverage] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn mkUrl(buf: []u8, http_port: u16, path: []const u8): []const u8 {
    return std.fmt.bufPrint(buf, "http://127.0.0.1:{d}{s}", .{ http_port, path }) catch "";
}

fn startJS(page: *Page, opts: JSCoverageOptions): bool {
    page.coverage().startJSCoverage(opts) catch return false;
    return true;
}

fn startCSS(page: *Page, opts: CSSCoverageOptions): bool {
    page.coverage().startCSSCoverage(opts) catch return false;
    return true;
}

pub fn runCoverageSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 24 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 24 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 24 };
    let ubuf: [160]u8 = undefined;
    let ubuf2: [160]u8 = undefined;
    let ebuf: [512]u8 = undefined;
    const empty_url = mkUrl(&ubuf2, http_port, "/empty.html");

    // 1. JSCoverage should work
    if (matchCase(case_filter, "JSCoverage should work")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/simple.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.indexOf(u8, entries[0].url(), "/jscoverage/simple.html") != null) {
                const rs = entries[0].rangeSlice();
                if (rs.len == 2 && rs[0].start == 0 && rs[0].end == 17 && rs[1].start == 35 && rs[1].end == 61) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "1. JSCoverage should work", *passed, *failed);
    }

    // 2. JSCoverage should report sourceURLs
    if (matchCase(case_filter, "JSCoverage sourceURLs")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/sourceurl.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.eql(u8, entries[0].url(), "nicename.js")) ok = true;
        }
        checkCase(ok, "2. JSCoverage should report sourceURLs", *passed, *failed);
    }

    // 3. JSCoverage should ignore eval() scripts by default
    if (matchCase(case_filter, "ignore eval")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/eval.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            if (rep.slice().len == 1) ok = true;
        }
        checkCase(ok, "3. JSCoverage should ignore eval() scripts by default", *passed, *failed);
    }

    // 4. JSCoverage should not ignore eval() scripts if reportAnonymousScripts is true
    if (matchCase(case_filter, "reportAnonymousScripts")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{ report_anonymous_scripts: true })) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/eval.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            let non_dbg: usize = 0;
            for (ent of rep.slice()) {
                if (!std.mem.startsWith(u8, ent.url(), "debugger://")) non_dbg += 1;
            }
            if (non_dbg == 1) ok = true;
        }
        checkCase(ok, "4. JSCoverage reportAnonymousScripts includes eval()", *passed, *failed);
    }

    // 5. JSCoverage should ignore pptr internal scripts if reportAnonymousScripts is true
    if (matchCase(case_filter, "internal scripts")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{ report_anonymous_scripts: true })) {
            page.goto(empty_url, GoToOptions{}) catch {};
            * = page.evaluate("console.log('foo')", &ebuf) catch EvaluateResult{};
            * = page.evaluate("(() => console.log('bar'))()", &ebuf) catch EvaluateResult{};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            if (rep.slice().len == 0) ok = true;
        }
        checkCase(ok, "5. JSCoverage ignores internal scripts when reportAnonymousScripts=true", *passed, *failed);
    }

    // 6. JSCoverage should report multiple scripts
    if (matchCase(case_filter, "JSCoverage multiple")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/multiple.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 2) {
                let has1 = false;
                let has2 = false;
                for (ent of entries) {
                    if (std.mem.indexOf(u8, ent.url(), "/jscoverage/script1.js") != null) has1 = true;
                    if (std.mem.indexOf(u8, ent.url(), "/jscoverage/script2.js") != null) has2 = true;
                }
                ok = has1 && has2;
            }
        }
        checkCase(ok, "6. JSCoverage should report multiple scripts", *passed, *failed);
    }

    // 7. JSCoverage should report right ranges
    if (matchCase(case_filter, "right ranges")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/ranges.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1) {
                const rs = entries[0].rangeSlice();
                const txt = entries[0].text();
                if (rs.len == 2 && rs[1].end <= txt.len) {
                    const s1 = txt[rs[0].start..rs[0].end];
                    const s2 = txt[rs[1].start..rs[1].end];
                    if (std.mem.eql(u8, s1, "\n") && std.mem.eql(u8, s2, "console.log('used!');if(true===false)")) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "7. JSCoverage should report right ranges", *passed, *failed);
    }

    // 8. JSCoverage per function scope
    if (matchCase(case_filter, "per function")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{ use_block_coverage: false })) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/ranges.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1) {
                const rs = entries[0].rangeSlice();
                const txt = entries[0].text();
                if (rs.len == 2 && rs[1].end <= txt.len) {
                    const s1 = txt[rs[0].start..rs[0].end];
                    const s2 = txt[rs[1].start..rs[1].end];
                    if (std.mem.eql(u8, s1, "\n") && std.mem.eql(u8, s2, "console.log('used!');if(true===false)console.log('unused!');")) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "8. JSCoverage per function scope", *passed, *failed);
    }

    // 9. JSCoverage unused script
    if (matchCase(case_filter, "JSCoverage unused")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/unused.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.indexOf(u8, entries[0].url(), "unused.html") != null && entries[0].rangeSlice().len == 0) {
                ok = true;
            }
        }
        checkCase(ok, "9. JSCoverage should report scripts that have no coverage", *passed, *failed);
    }

    // 10. JSCoverage conditionals (involved.html)
    if (matchCase(case_filter, "JSCoverage conditionals")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/involved.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            if (rep.slice().len >= 1 && rep.slice()[0].rangeSlice().len >= 1) ok = true;
        }
        checkCase(ok, "10. JSCoverage should work with conditionals", *passed, *failed);
    }

    // 11. JSCoverage debugger statement
    if (matchCase(case_filter, "debugger")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{})) {
            page.goto(empty_url, GoToOptions{}) catch {};
            * = page.evaluate("(() => { debugger; })()", &ebuf) catch EvaluateResult{};
            * = page.coverage().stopJSCoverage() catch CoverageReport{};
            ok = true;
        }
        checkCase(ok, "11. JSCoverage should not hang on debugger statement", *passed, *failed);
    }

    // 12. JSCoverage resetOnNavigation
    if (matchCase(case_filter, "JSCoverage resetOnNavigation")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{ reset_on_navigation: true })) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/multiple.html"), GoToOptions{}) catch {};
            page.goto(empty_url, GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            if (rep.slice().len == 0) ok = true;
        }
        checkCase(ok, "12. JSCoverage resetOnNavigation clears across navigations", *passed, *failed);
    }

    // 13. JSCoverage includeRawScriptCoverage
    if (matchCase(case_filter, "includeRawScriptCoverage")) {
        let ok = false;
        if (startJS(page, JSCoverageOptions{ include_raw_script_coverage: true })) {
            page.goto(mkUrl(&ubuf, http_port, "/jscoverage/simple.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopJSCoverage() catch CoverageReport{};
            // Gap: CoverageEntry in packages/puppeteer/src/coverage.cp lacks raw_script_coverage field
            if (rep.slice().len == 1 && false) ok = true;
        }
        checkCase(ok, "13. JSCoverage includeRawScriptCoverage (CoverageEntry lacks raw_script_coverage)", *passed, *failed);
    }

    // 14. CSSCoverage should work
    if (matchCase(case_filter, "CSSCoverage should work")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/simple.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.indexOf(u8, entries[0].url(), "/csscoverage/simple.html") != null) {
                const rs = entries[0].rangeSlice();
                const txt = entries[0].text();
                if (rs.len == 1 && rs[0].start == 1 && rs[0].end == 22 && rs[0].end <= txt.len) {
                    if (std.mem.eql(u8, txt[rs[0].start..rs[0].end], "div { color: green; }")) ok = true;
                }
            }
        }
        checkCase(ok, "14. CSSCoverage should work", *passed, *failed);
    }

    // 15. CSSCoverage should report sourceURLs
    if (matchCase(case_filter, "CSSCoverage sourceURLs")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/sourceurl.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.eql(u8, entries[0].url(), "nicename.css")) ok = true;
        }
        checkCase(ok, "15. CSSCoverage should report sourceURLs", *passed, *failed);
    }

    // 16. CSSCoverage should report multiple stylesheets
    if (matchCase(case_filter, "CSSCoverage multiple")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/multiple.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 2) {
                let has1 = false;
                let has2 = false;
                for (ent of entries) {
                    if (std.mem.indexOf(u8, ent.url(), "/csscoverage/stylesheet1.css") != null) has1 = true;
                    if (std.mem.indexOf(u8, ent.url(), "/csscoverage/stylesheet2.css") != null) has2 = true;
                }
                ok = has1 && has2;
            }
        }
        checkCase(ok, "16. CSSCoverage should report multiple stylesheets", *passed, *failed);
    }

    // 17. CSSCoverage unused
    if (matchCase(case_filter, "CSSCoverage unused")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/unused.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.eql(u8, entries[0].url(), "unused.css") && entries[0].rangeSlice().len == 0) ok = true;
        }
        checkCase(ok, "17. CSSCoverage should report stylesheets with no coverage", *passed, *failed);
    }

    // 18. CSSCoverage media queries
    if (matchCase(case_filter, "media queries")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/media.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && std.mem.indexOf(u8, entries[0].url(), "/csscoverage/media.html") != null) {
                const rs = entries[0].rangeSlice();
                if (rs.len == 2 && rs[0].start == 8 && rs[0].end == 15 && rs[1].start == 17 && rs[1].end == 38) ok = true;
            }
        }
        checkCase(ok, "18. CSSCoverage should work with media queries", *passed, *failed);
    }

    // 19. CSSCoverage complicated usecases (involved.html)
    if (matchCase(case_filter, "CSSCoverage involved")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/involved.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            if (rep.slice().len >= 1) ok = true;
        }
        checkCase(ok, "19. CSSCoverage should work with complicated usecases", *passed, *failed);
    }

    // 20. CSSCoverage empty stylesheets
    if (matchCase(case_filter, "empty stylesheets")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{})) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/empty.html"), GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            const entries = rep.slice();
            if (entries.len == 1 && entries[0].text().len == 0) ok = true;
        }
        checkCase(ok, "20. CSSCoverage should work with empty stylesheets", *passed, *failed);
    }

    // 21. CSSCoverage ignore injected stylesheets
    if (matchCase(case_filter, "injected stylesheets")) {
        let ok = false;
        page.goto(empty_url, GoToOptions{}) catch {};
        if (startCSS(page, CSSCoverageOptions{})) {
            * = page.evaluate("(() => { const s = document.createElement('style'); s.textContent = 'body { margin: 10px; }'; document.head.appendChild(s); return window.getComputedStyle(document.body).margin; })()", &ebuf) catch EvaluateResult{};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            if (rep.slice().len == 0) ok = true;
        }
        checkCase(ok, "21. CSSCoverage should ignore injected stylesheets", *passed, *failed);
    }

    // 22. CSSCoverage recently loaded stylesheet
    if (matchCase(case_filter, "recently loaded")) {
        let ok = false;
        page.goto(empty_url, GoToOptions{}) catch {};
        if (startCSS(page, CSSCoverageOptions{})) {
            let js_buf: [512]u8 = undefined;
            const css_url = mkUrl(&ubuf, http_port, "/csscoverage/stylesheet1.css");
            const js = std.fmt.bufPrint(&js_buf, "(() => {{ const l = document.createElement('link'); l.rel='stylesheet'; l.href='{s}'; document.head.appendChild(l); }})()", .{css_url}) catch "";
            * = page.evaluate(js, &ebuf) catch EvaluateResult{};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            if (rep.slice().len == 1) ok = true;
        }
        checkCase(ok, "22. CSSCoverage should work with recently loaded stylesheet", *passed, *failed);
    }

    // 23. CSSCoverage resetOnNavigation: false
    if (matchCase(case_filter, "CSSCoverage resetOnNavigation false")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{ reset_on_navigation: false })) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/multiple.html"), GoToOptions{}) catch {};
            page.goto(empty_url, GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            if (rep.slice().len == 2) ok = true;
        }
        checkCase(ok, "23. CSSCoverage resetOnNavigation=false keeps across navigations", *passed, *failed);
    }

    // 24. CSSCoverage resetOnNavigation: true
    if (matchCase(case_filter, "CSSCoverage resetOnNavigation true")) {
        let ok = false;
        if (startCSS(page, CSSCoverageOptions{ reset_on_navigation: true })) {
            page.goto(mkUrl(&ubuf, http_port, "/csscoverage/multiple.html"), GoToOptions{}) catch {};
            page.goto(empty_url, GoToOptions{}) catch {};
            const rep = page.coverage().stopCSSCoverage() catch CoverageReport{};
            if (rep.slice().len == 0) ok = true;
        }
        checkCase(ok, "24. CSSCoverage resetOnNavigation=true clears across navigations", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
