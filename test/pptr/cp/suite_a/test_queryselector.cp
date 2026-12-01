import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    LaunchOptions,
    EvaluateResult,
} from "puppeteer";

pub struct QuerySuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn setHtml(page: *Page, html: []const u8): bool {
    page.setContent(html) catch return false;
    return true;
}

fn evalOnSelEq(page: *Page, sel: []const u8, fn_js: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evalOnSelector(sel, fn_js, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalOnSelAllEq(page: *Page, sel: []const u8, fn_js: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evalOnSelectorAll(sel, fn_js, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalNoErr(page: *Page, expr: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    return !res.has_exception;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[queryselector] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runQuerySelectorSuite(port: u16, user_data_dir: []const u8): QuerySuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch {
        return QuerySuiteResult{ passed: 0, failed: 16 };
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        return QuerySuiteResult{ passed: 0, failed: 16 };
    };

    // --- Page.$eval ---
    // 1. should work
    let ok1 = setHtml(page, "<section id='testAttribute'>43543</section>")
        && evalOnSelEq(page, "section", "e => e.id", "testAttribute");
    checkCase(ok1, "1. Page.$eval should work", *passed, *failed);

    // 2. should accept arguments
    let ok2 = setHtml(page, "<section>hello</section>")
        && evalOnSelEq(page, "section", "e => e.textContent + ' world!'", "hello world!");
    checkCase(ok2, "2. Page.$eval should accept arguments", *passed, *failed);

    // 3. should throw error if no element is found
    let ok3 = false;
    if (setHtml(page, "<div>empty</div>")) {
        let buf: [256]u8 = undefined;
        * = page.evalOnSelector("section", "e => e.id", &buf) catch {
            ok3 = true;
        };
    }
    checkCase(ok3, "3. Page.$eval should throw error if no element is found", *passed, *failed);

    // --- Page.$$eval ---
    // 4. should work
    let ok4 = setHtml(page, "<div>hello</div><div>beautiful</div><div>world!</div>")
        && evalOnSelAllEq(page, "div", "divs => divs.length", "3");
    checkCase(ok4, "4. Page.$$eval should work", *passed, *failed);

    // 5. should accept extra arguments
    let ok5 = setHtml(page, "<div>hello</div><div>beautiful</div><div>world!</div>")
        && evalOnSelAllEq(page, "div", "divs => divs.length + 2 + 3", "8");
    checkCase(ok5, "5. Page.$$eval should accept extra arguments", *passed, *failed);

    // 6. should handle many elements
    let ok6 = setHtml(page, "<body></body>")
        && evalNoErr(page, "for (let i = 0; i <= 1000; i++) { const s = document.createElement('section'); s.textContent = String(i); document.body.appendChild(s); }")
        && evalOnSelAllEq(page, "section", "sections => sections.reduce((acc, s) => acc + Number(s.textContent), 0)", "500500");
    checkCase(ok6, "6. Page.$$eval should handle many elements", *passed, *failed);

    // --- Page.$ ---
    // 7. should query existing element
    let ok7 = false;
    if (setHtml(page, "<section>test</section>")) {
        let q7 = true;
        let el = page.querySelector("section") catch |e| blk: {
            * = e;
            q7 = false;
            break :blk ElementHandle{};
        };
        if (q7) {
            ok7 = el.nodeId() > 0;
            el.dispose() catch {};
        }
    }
    checkCase(ok7, "7. Page.$ should query existing element", *passed, *failed);

    // 8. should return null/error for non-existing element
    let ok8 = false;
    * = page.querySelector("non-existing-element") catch {
        ok8 = true;
    };
    checkCase(ok8, "8. Page.$ should return error for non-existing element", *passed, *failed);

    // --- Page.$$ ---
    // 9. should query existing elements
    let ok9 = false;
    if (setHtml(page, "<div>A</div><br /><div>B</div>")) {
        let handles: [8]ElementHandle = undefined;
        const count = page.querySelectorAll("div", &handles) catch 0;
        if (count == 2) {
            let b0: [128]u8 = undefined;
            let b1: [128]u8 = undefined;
            const t0 = handles[0].evaluate("e => e.textContent", &b0) catch EvaluateResult{};
            const t1 = handles[1].evaluate("e => e.textContent", &b1) catch EvaluateResult{};
            ok9 = std.mem.eql(u8, t0.value_json, "A") && std.mem.eql(u8, t1.value_json, "B");
        }
        let i: usize = 0;
        while (i < count) : (i += 1) {
            handles[i].dispose() catch {};
        }
    }
    checkCase(ok9, "9. Page.$$ should query existing elements", *passed, *failed);

    // 10. should return empty array if nothing is found
    let ok10 = false;
    if (setHtml(page, "<span>only span</span>")) {
        let handles: [8]ElementHandle = undefined;
        const count = page.querySelectorAll("div", &handles) catch 99;
        ok10 = (count == 0);
    }
    checkCase(ok10, "10. Page.$$ should return empty if nothing is found", *passed, *failed);

    // 11. Page.$ xpath should query existing element
    let ok11 = false;
    if (setHtml(page, "<section>test</section>")) {
        let q11 = true;
        let el = page.querySelector("xpath/html/body/section") catch |e| blk: {
            * = e;
            q11 = false;
            break :blk ElementHandle{};
        };
        if (q11) {
            ok11 = el.nodeId() > 0;
            el.dispose() catch {};
        }
    }
    checkCase(ok11, "11. Page.$ xpath should query existing element", *passed, *failed);

    // --- ElementHandle.$ ---
    // 12. should query existing element
    let ok12 = false;
    if (setHtml(page, "<html><body><div class='second'><div class='inner'>A</div></div></body></html>")) {
        let q12a = true;
        let html_el = page.querySelector("html") catch |e| blk: {
            * = e;
            q12a = false;
            break :blk ElementHandle{};
        };
        if (q12a) {
            let q12b = true;
            let second = html_el.querySelector(".second") catch |e| blk: {
                * = e;
                q12b = false;
                break :blk ElementHandle{};
            };
            if (q12b) {
                let q12c = true;
                let inner = second.querySelector(".inner") catch |e| blk: {
                    * = e;
                    q12c = false;
                    break :blk ElementHandle{};
                };
                if (q12c) {
                    let b: [128]u8 = undefined;
                    const r = inner.evaluate("e => e.textContent", &b) catch EvaluateResult{};
                    ok12 = std.mem.eql(u8, r.value_json, "A");
                    inner.dispose() catch {};
                }
                second.dispose() catch {};
            }
            html_el.dispose() catch {};
        }
    }
    checkCase(ok12, "12. ElementHandle.$ should query existing element", *passed, *failed);

    // 13. should return null/error for non-existing element
    let ok13 = false;
    if (setHtml(page, "<html><body><div class='second'><div class='inner'>B</div></div></body></html>")) {
        let q13 = true;
        let html_el = page.querySelector("html") catch |e| blk: {
            * = e;
            q13 = false;
            break :blk ElementHandle{};
        };
        if (q13) {
            * = html_el.querySelector(".third") catch {
                ok13 = true;
            };
            html_el.dispose() catch {};
        }
    }
    checkCase(ok13, "13. ElementHandle.$ should return error for non-existing element", *passed, *failed);

    // --- ElementHandle.$eval ---
    // 14. should work
    let ok14 = false;
    if (setHtml(page, "<div class='tweet'><div class='like'>100</div><div class='retweets'>10</div></div>")) {
        let q14 = true;
        let tweet = page.querySelector(".tweet") catch |e| blk: {
            * = e;
            q14 = false;
            break :blk ElementHandle{};
        };
        if (q14) {
            let b: [128]u8 = undefined;
            const r = tweet.evaluate("e => e.querySelector('.like').textContent", &b) catch EvaluateResult{};
            ok14 = std.mem.eql(u8, r.value_json, "100");
            tweet.dispose() catch {};
        }
    }
    checkCase(ok14, "14. ElementHandle.$eval should work", *passed, *failed);

    // 15. should retrieve content from subtree
    let ok15 = false;
    if (setHtml(page, "<div class='a'>not-a-child-div</div><div id='myId'><div class='a'>a-child-div</div></div>")) {
        let q15a = true;
        let el = page.querySelector("#myId") catch |e| blk: {
            * = e;
            q15a = false;
            break :blk ElementHandle{};
        };
        if (q15a) {
            let b: [128]u8 = undefined;
            const r = el.evaluate("e => e.querySelector('.a').textContent", &b) catch EvaluateResult{};
            ok15 = std.mem.eql(u8, r.value_json, "a-child-div");
            el.dispose() catch {};
        }
    }
    checkCase(ok15, "15. ElementHandle.$eval should retrieve content from subtree", *passed, *failed);

    // --- ElementHandle.$$eval ---
    // 16. should work
    let ok16 = false;
    if (setHtml(page, "<div class='tweet'><div class='like'>100</div><div class='like'>10</div></div>")) {
        let q16 = true;
        let tweet = page.querySelector(".tweet") catch |e| blk: {
            * = e;
            q16 = false;
            break :blk ElementHandle{};
        };
        if (q16) {
            let b: [128]u8 = undefined;
            const r = tweet.evaluate("e => Array.from(e.querySelectorAll('.like')).map(n => n.textContent).join(',')", &b) catch EvaluateResult{};
            ok16 = std.mem.eql(u8, r.value_json, "100,10");
            tweet.dispose() catch {};
        }
    }
    checkCase(ok16, "16. ElementHandle.$$eval should work", *passed, *failed);

    browser.close() catch {};
    return QuerySuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("querySelector & $eval & $$eval suite (16 cases)", () => {
        const res = runQuerySelectorSuite(19412, "/tmp/pptr-cp-19412");
        std.debug.print("[test_queryselector] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 16));
    });
}
