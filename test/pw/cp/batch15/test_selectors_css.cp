import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[selectors_css] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_css] FAIL: {s}\n", .{name});
    }
}

fn evalOneEq(page: *Page, alloc: std.mem.Allocator, sel: []const u8, expr: []const u8, expected: []const u8): bool {
    const res = page.locator(sel).first().evaluate(alloc, expr) catch return false;
    defer alloc.free(res);
    return std.mem.eql(u8, res, expected);
}

fn evalAllEq(page: *Page, alloc: std.mem.Allocator, sel: []const u8, expr: []const u8, expected: []const u8): bool {
    const res = page.locator(sel).evaluateAll(alloc, expr) catch return false;
    defer alloc.free(res);
    return std.mem.eql(u8, res, expected);
}

fn evalAllCount(page: *Page, alloc: std.mem.Allocator, sel: []const u8, expected: usize): bool {
    const res = page.locator(sel).evaluateAll(alloc, "els => els.length") catch return false;
    defer alloc.free(res);
    let buf: [32]u8 = undefined;
    const exp_s = std.fmt.bufPrint(&buf, "{d}", .{expected}) catch return false;
    return std.mem.eql(u8, res, exp_s);
}

fn evalNone(page: *Page, sel: []const u8): bool {
    const c = page.locator(sel).count() catch return false;
    return c == 0;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[selectors_css] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let ds_buf: [128]u8 = undefined;
    const ds_url = std.fmt.bufPrint(&ds_buf, "http://127.0.0.1:{d}/deep-shadow.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[selectors_css] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_css] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work with large DOM @smoke
    if (shouldRunCase(case_filter, "should work with large DOM @smoke")) {
        * = page.evaluate(
            "(() => { let id = 0; const next = (tag) => { const e = document.createElement(tag); const eid = ++id; e.textContent = 'id' + eid; e.id = '' + eid; return e; }; const generate = (depth) => { const div = next('div'); div.appendChild(next('span')); div.appendChild(next('span')); if (depth > 0) { div.appendChild(generate(depth - 1)); div.appendChild(generate(depth - 1)); } return div; }; document.body.innerHTML = ''; document.body.appendChild(generate(6)); })()",
        ) catch "";
        const sels: [9][]const u8 = [
            "div div div span",
            "div > div div > span",
            "div + div div div span + span",
            "div ~ div div > span ~ span",
            "div > div > div + div > div + div > span ~ span",
            "div div div div div div span",
            "div > div > div > div > div > div > span",
            "div ~ div div ~ div div ~ div span",
            "span",
        ];
        let ok = true;
        for (sel of sels) {
            const c1 = page.locator(sel).evaluateAll(alloc, "els => els.length") catch {
                ok = false;
                break;
            };
            defer alloc.free(c1);
            let q_buf: [256]u8 = undefined;
            const q_expr = std.fmt.bufPrint(&q_buf, "document.querySelectorAll('{s}').length", .{sel}) catch {
                ok = false;
                break;
            };
            const c2 = page.evaluate(q_expr) catch {
                ok = false;
                break;
            };
            if (!std.mem.eql(u8, c1, extractCdpValue(c2))) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "should work with large DOM @smoke", ok);
    }

    // 2. should work for open shadow roots
    if (shouldRunCase(case_filter, "should work for open shadow roots")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalOneEq(page, alloc, "css=span", "e => e.textContent", "Hello from root1");
        ok = ok && evalOneEq(page, alloc, "css=[attr=\"value\\ space\"]", "e => e.textContent", "Hello from root3 #2");
        ok = ok && evalOneEq(page, alloc, "css=div div span", "e => e.textContent", "Hello from root2");
        ok = ok && evalOneEq(page, alloc, "css=div span + span", "e => e.textContent", "Hello from root3 #2");
        ok = ok && evalOneEq(page, alloc, "css=#target", "e => e.textContent", "Hello from root2");
        ok = ok && evalNone(page, "css=div div div #target");
        ok = ok && evalOneEq(page, alloc, "css=section > div div span", "e => e.textContent", "Hello from root2");
        ok = ok && evalOneEq(page, alloc, "css=section > div div span:nth-child(2)", "e => e.textContent", "Hello from root3 #2");
        ok = ok && evalNone(page, "css=section div div div div");
        checkCase(&passed, &failed, "should work for open shadow roots", ok);
    }

    // 3. should work with > combinator and spaces
    if (shouldRunCase(case_filter, "should work with > combinator and spaces")) {
        page.setContent("<div foo=\"bar\" bar=\"baz\"><span></span></div>") catch {};
        const expr = "e => e.outerHTML";
        const exp = "<span></span>";
        let ok = evalOneEq(page, alloc, "div[foo=\"bar\"] > span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"]> span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"] >span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"]>span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"]   >    span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"][bar=\"baz\"] > span", expr, exp);
        ok = ok && evalOneEq(page, alloc, "div[foo=\"bar\"][bar=\"baz\"]>span", expr, exp);
        checkCase(&passed, &failed, "should work with > combinator and spaces", ok);
    }

    // 4. should work with comma separated list
    if (shouldRunCase(case_filter, "should work with comma separated list")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=span,section #root1", 5);
        ok = ok && evalAllCount(page, alloc, "css=section #root1, div span", 5);
        ok = ok && evalOneEq(page, alloc, "css=doesnotexist , section #root1", "e => e.id", "root1");
        ok = ok && evalAllCount(page, alloc, "css=doesnotexist ,section #root1", 1);
        ok = ok && evalAllCount(page, alloc, "css=span,div span", 4);
        ok = ok && evalAllCount(page, alloc, "css=#target,[attr=\"value\\ space\"]", 2);
        checkCase(&passed, &failed, "should work with comma separated list", ok);
    }

    // 5. should keep dom order with comma separated list
    if (shouldRunCase(case_filter, "should keep dom order with comma separated list")) {
        page.setContent("<section><span><div><x></x><y></y></div></span></section>") catch {};
        const expr = "els => els.map(e => e.nodeName).join(',')";
        let ok = evalAllEq(page, alloc, "css=span,div", expr, "SPAN,DIV");
        ok = ok && evalAllEq(page, alloc, "css=div,span", expr, "SPAN,DIV");
        ok = ok && evalAllEq(page, alloc, "css=span div, div", expr, "DIV");
        ok = ok && evalAllEq(page, alloc, "*css=section >> css=div,span", expr, "SECTION");
        ok = ok && evalAllEq(page, alloc, "css=section >> *css=div >> css=x,y", expr, "DIV");
        ok = ok && evalAllEq(page, alloc, "css=section >> *css=div,span >> css=x,y", expr, "SPAN,DIV");
        checkCase(&passed, &failed, "should keep dom order with comma separated list", ok);
    }

    // 6. should return multiple captures for the same node
    if (shouldRunCase(case_filter, "should return multiple captures for the same node")) {
        page.setContent("<div><div><div><span></span></div></div></div>") catch {};
        const ok = evalAllEq(page, alloc, "*css=div >> span", "els => els.map(e => e.nodeName).join(',')", "DIV,DIV,DIV");
        checkCase(&passed, &failed, "should return multiple captures for the same node", ok);
    }

    // 7. should return multiple captures when going up the hierarchy
    if (shouldRunCase(case_filter, "should return multiple captures when going up the hierarchy")) {
        page.setContent("<section>Hello<ul><li></li><li></li></ul></section>") catch {};
        const ok = evalAllEq(page, alloc, "*css=li >> ../.. >> text=Hello", "els => els.map(e => e.nodeName).join(',')", "LI,LI");
        checkCase(&passed, &failed, "should return multiple captures when going up the hierarchy", ok);
    }

    // 8. should work with comma separated list in various positions
    if (shouldRunCase(case_filter, "should work with comma separated list in various positions")) {
        page.setContent("<section><span><div><x></x><y></y></div></span></section>") catch {};
        const expr = "els => els.map(e => e.nodeName).join(',')";
        let ok = evalAllEq(page, alloc, "css=span,div >> css=x,y", expr, "X,Y");
        ok = ok && evalAllEq(page, alloc, "css=span,div >> css=x", expr, "X");
        ok = ok && evalAllEq(page, alloc, "css=div >> css=x,y", expr, "X,Y");
        ok = ok && evalAllEq(page, alloc, "css=section >> css=div >> css=x", expr, "X");
        ok = ok && evalAllEq(page, alloc, "css=section >> css=span >> css=div >> css=y", expr, "Y");
        ok = ok && evalAllEq(page, alloc, "css=section >> css=div,span >> css=x,y", expr, "X,Y");
        checkCase(&passed, &failed, "should work with comma separated list in various positions", ok);
    }

    // 9. should work with comma inside text
    if (shouldRunCase(case_filter, "should work with comma inside text")) {
        page.setContent("<span></span><div attr=\"hello,world!\"></div>") catch {};
        const expr = "e => e.outerHTML";
        const exp = "<div attr=\"hello,world!\"></div>";
        let ok = evalOneEq(page, alloc, "css=div[attr=\"hello,world!\"]", expr, exp);
        ok = ok && evalOneEq(page, alloc, "css=[attr=\"hello,world!\"]", expr, exp);
        ok = ok && evalOneEq(page, alloc, "css=div[attr='hello,world!']", expr, exp);
        ok = ok && evalOneEq(page, alloc, "css=div[attr=\"hello,world!\"],span", expr, "<span></span>");
        checkCase(&passed, &failed, "should work with comma inside text", ok);
    }

    // 10. should work with attribute selectors
    if (shouldRunCase(case_filter, "should work with attribute selectors")) {
        page.setContent("<div attr=\"hello world\" attr2=\"hello-''>>foo=bar[]\" attr3=\"] span\"><span></span></div>") catch {};
        * = page.evaluate("window.div = document.querySelector('div')") catch "";
        const sels: [12][]const u8 = [
            "[attr=\"hello world\"]",
            "[attr = \"hello world\"]",
            "[attr ~= world]",
            "[attr ^=hello ]",
            "[attr $= world ]",
            "[attr *= \"llo wor\" ]",
            "[attr2 |= hello]",
            "[attr = \"Hello World\" i ]",
            "[attr *= \"llo WOR\"i]",
            "[attr $= woRLD i]",
            "[attr2 = \"hello-''>>foo=bar[]\"]",
            "[attr2 $=\"foo=bar[]\"]",
        ];
        let ok = true;
        for (sel of sels) {
            if (!evalOneEq(page, alloc, sel, "e => e === window.div", "true")) {
                ok = false;
                break;
            }
        }
        ok = ok && evalOneEq(page, alloc, "[attr*=hello] span", "e => e.parentNode === window.div", "true");
        ok = ok && evalOneEq(page, alloc, "[attr*=hello] >> span", "e => e.parentNode === window.div", "true");
        ok = ok && evalOneEq(page, alloc, "[attr3=\"] span\"] >> span", "e => e.parentNode === window.div", "true");
        checkCase(&passed, &failed, "should work with attribute selectors", ok);
    }

    // 11. should not match root after >>
    if (shouldRunCase(case_filter, "should not match root after >>")) {
        page.setContent("<section><div>test</div></section>") catch {};
        const ok = evalNone(page, "css=section >> css=section");
        checkCase(&passed, &failed, "should not match root after >>", ok);
    }

    // 12. should work with numerical id
    if (shouldRunCase(case_filter, "should work with numerical id")) {
        page.setContent("<section id=\"123\"></section>") catch {};
        const c = page.locator("#\\31\\32\\33").count() catch 0;
        checkCase(&passed, &failed, "should work with numerical id", c == 1);
    }

    // 13. should work with wrong-case id
    if (shouldRunCase(case_filter, "should work with wrong-case id")) {
        page.setContent("<section id=\"Hello\"></section>") catch {};
        let ok = evalOneEq(page, alloc, "#Hello", "e => e.tagName", "SECTION");
        ok = ok && evalOneEq(page, alloc, "#hello", "e => e.tagName", "SECTION");
        ok = ok && evalOneEq(page, alloc, "#HELLO", "e => e.tagName", "SECTION");
        ok = ok && evalOneEq(page, alloc, "#helLO", "e => e.tagName", "SECTION");
        checkCase(&passed, &failed, "should work with wrong-case id", ok);
    }

    // 14. should work with *
    if (shouldRunCase(case_filter, "should work with *")) {
        page.setContent("<div id=div1></div><div id=div2><span><span></span></span></div>") catch {};
        let ok = evalAllCount(page, alloc, "*", 7);
        ok = ok && evalAllCount(page, alloc, "*#div1", 1);
        ok = ok && evalAllCount(page, alloc, "*:not(#div1)", 6);
        ok = ok && evalAllCount(page, alloc, "*:not(div)", 5);
        ok = ok && evalAllCount(page, alloc, "*:not(span)", 5);
        ok = ok && evalAllCount(page, alloc, "*:not(*)", 0);
        ok = ok && evalAllCount(page, alloc, "*:is(*)", 7);
        ok = ok && evalAllCount(page, alloc, "* *", 6);
        ok = ok && evalAllCount(page, alloc, "div > *", 1);
        ok = ok && evalAllCount(page, alloc, "div *", 2);
        ok = ok && evalAllCount(page, alloc, "* > *", 6);
        checkCase(&passed, &failed, "should work with *", ok);
    }

    // 15. should work with :nth-child
    if (shouldRunCase(case_filter, "should work with :nth-child")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=span:nth-child(odd)", 3);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(even)", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(n+1)", 4);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(n+2)", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(2n)", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(2n+1)", 3);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(-n)", 0);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(-n+1)", 3);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(-n+2)", 4);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(23n+2)", 1);
        checkCase(&passed, &failed, "should work with :nth-child", ok);
    }

    // 16. should work with :nth-child(of) notation with nested functions
    if (shouldRunCase(case_filter, "should work with :nth-child(of) notation with nested functions")) {
        page.setContent("<div><span>span1</span><span class=foo>span2<dd></dd></span><span class=foo>span3<dd class=marker></dd></span><span class=foo>span4<dd class=marker></dd></span><span class=foo>span5<dd></dd></span><span>span6</span></div>") catch {};
        const expr = "els => els.map(e => e.textContent).join(',')";
        let ok = evalAllEq(page, alloc, "css=span:nth-child(1)", expr, "span1");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-child(1 of .foo)", expr, "span2");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-child(1 of .foo:has(dd.marker))", expr, "span3");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-last-child(1 of .foo:has(dd.marker))", expr, "span4");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-last-child(1 of .foo)", expr, "span5");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-last-child(  1  )", expr, "span6");
        ok = ok && evalAllEq(page, alloc, "css=span:nth-child(1 of .foo:nth-child(3))", expr, "span3");
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(1 of .foo:nth-child(6))", 0);
        checkCase(&passed, &failed, "should work with :nth-child(of) notation with nested functions", ok);
    }

    // 17. should work with :not
    if (shouldRunCase(case_filter, "should work with :not")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=div:not(#root1)", 2);
        ok = ok && evalAllCount(page, alloc, "css=body :not(span)", 4);
        ok = ok && evalAllCount(page, alloc, "css=div > :not(span):not(div)", 0);
        checkCase(&passed, &failed, "should work with :not", ok);
    }

    // 18. should work with ~
    if (shouldRunCase(case_filter, "should work with ~")) {
        page.setContent("<div id=div1></div><div id=div2></div><div id=div3></div><div id=div4></div><div id=div5></div><div id=div6></div>") catch {};
        const expr = "els => els.map(e => e.id).join(',')";
        let ok = evalAllEq(page, alloc, "#div3 >> :scope ~ div", expr, "div4,div5,div6");
        ok = ok && evalAllEq(page, alloc, "#div3 >> :scope ~ *", expr, "div4,div5,div6");
        ok = ok && evalAllEq(page, alloc, "#div3 >> ~ div", expr, "div4,div5,div6");
        ok = ok && evalAllEq(page, alloc, "#div3 >> #div1 ~ :scope", expr, "div3");
        ok = ok && evalAllCount(page, alloc, "#div3 >> #div4 ~ :scope", 0);
        ok = ok && evalAllCount(page, alloc, "css=#div1 ~ div ~ #div6", 1);
        ok = ok && evalAllCount(page, alloc, "css=#div1 ~ div ~ div", 4);
        ok = ok && evalAllCount(page, alloc, "css=#div3 ~ div ~ div", 2);
        ok = ok && evalAllCount(page, alloc, "css=#div5 ~ div ~ div", 0);
        checkCase(&passed, &failed, "should work with ~", ok);
    }

    // 19. should work with +
    if (shouldRunCase(case_filter, "should work with +")) {
        page.setContent("<section><div id=div1></div><div id=div2></div><div id=div3></div><div id=div4></div><div id=div5></div><div id=div6></div></section>") catch {};
        const expr = "els => els.map(e => e.id).join(',')";
        let ok = evalAllEq(page, alloc, "#div1 >> :scope+div", expr, "div2");
        ok = ok && evalAllEq(page, alloc, "#div1 >> + div", expr, "div2");
        ok = ok && evalAllEq(page, alloc, "#div3 >> div + :scope", expr, "div3");
        ok = ok && evalAllCount(page, alloc, "#div3 >> #div1 + :scope", 0);
        ok = ok && evalAllCount(page, alloc, "css=#div1 ~ div + #div6", 1);
        ok = ok && evalAllCount(page, alloc, "css=#div3 + div + div", 1);
        ok = ok && evalAllCount(page, alloc, "css=section:has(:scope > div + #div2)", 1);
        ok = ok && evalAllCount(page, alloc, "css=section:has(:scope > div + #div1)", 0);
        ok = ok && evalOneEq(page, alloc, "css=div:has(:scope + #div5)", "e => e.id", "div4");
        checkCase(&passed, &failed, "should work with +", ok);
    }

    // 20. should work with spaces in :nth-child and :not
    if (shouldRunCase(case_filter, "should work with spaces in :nth-child and :not")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=span:nth-child(23n +2)", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child(23n+ 2)", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:nth-child( 23n + 2 )", 1);
        ok = ok && evalAllCount(page, alloc, "css=span:not(#root1 #target)", 3);
        ok = ok && evalAllCount(page, alloc, "css=span:not(:not(#root1 #target))", 1);
        ok = ok && evalAllCount(page, alloc, "css=div > :not(span)", 2);
        ok = ok && evalAllCount(page, alloc, "css=body :not(span, div)", 1);
        ok = ok && evalAllCount(page, alloc, "span:nth-child(23n+ 2) >> xpath=.", 1);
        checkCase(&passed, &failed, "should work with spaces in :nth-child and :not", ok);
    }

    // 21. should work with :is
    if (shouldRunCase(case_filter, "should work with :is")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=div:is(#root1)", 1);
        ok = ok && evalAllCount(page, alloc, "css=div:is(#root1, #target)", 1);
        ok = ok && evalAllCount(page, alloc, "css=div:is(span, #target)", 0);
        ok = ok && evalAllCount(page, alloc, "css=div:is(span, #root1 > *)", 2);
        ok = ok && evalAllCount(page, alloc, "css=div:is(section div)", 3);
        ok = ok && evalAllCount(page, alloc, "css=:is(div, span)", 7);
        ok = ok && evalAllCount(page, alloc, "css=#root1:has(:is(#root1))", 0);
        ok = ok && evalAllCount(page, alloc, "css=#root1:has(:is(:scope, #root1))", 1);
        checkCase(&passed, &failed, "should work with :is", ok);
    }

    // 22. should work with :has
    if (shouldRunCase(case_filter, "should work with :has")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=div:has(#target)", 2);
        ok = ok && evalAllCount(page, alloc, "css=div:has([data-testid=foo])", 3);
        ok = ok && evalAllCount(page, alloc, "css=div:has([attr*=value])", 2);
        page.setContent("<section><span></span><div></div></section><section><br></section>") catch {};
        ok = ok && evalAllCount(page, alloc, "section:has(span, div)", 1);
        ok = ok && evalAllCount(page, alloc, "section:has(br)", 1);
        ok = ok && evalAllCount(page, alloc, "section:has(span, br)", 2);
        ok = ok && evalAllCount(page, alloc, "section:has(span, br, div)", 2);
        checkCase(&passed, &failed, "should work with :has", ok);
    }

    // 23. should work with :scope
    if (shouldRunCase(case_filter, "should work with :scope")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalAllCount(page, alloc, "css=div:is(:scope#root1)", 0);
        ok = ok && evalAllCount(page, alloc, "css=div:is(:scope #root1)", 1);
        ok = ok && evalAllCount(page, alloc, "css=div:has(:scope > #target)", 1);
        ok = ok && evalAllCount(page, alloc, "css=:scope", 1);
        ok = ok && evalAllCount(page, alloc, "css=* :scope", 0);
        page.setContent("<article><div class=target>hello<span></span></div></article>") catch {};
        ok = ok && evalOneEq(page, alloc, "div >> :scope.target", "e => e.textContent", "hello");
        ok = ok && evalOneEq(page, alloc, "div >> :scope:nth-child(1)", "e => e.textContent", "hello");
        ok = ok && evalOneEq(page, alloc, "html:scope", "e => e.nodeName", "HTML");
        page.setContent("<section><span id=span1><span id=inner></span></span><span id=span2></span></section>") catch {};
        ok = ok && evalAllEq(page, alloc, "#span1 >> span:not(:has(:scope > div))", "els => els.map(e => e.id).join(',')", "inner");
        ok = ok && evalAllEq(page, alloc, "#span1 >> #inner,:scope", "els => els.map(e => e.id).join(',')", "span1,inner");
        checkCase(&passed, &failed, "should work with :scope", ok);
    }

    // 24. should work with :scope and class
    if (shouldRunCase(case_filter, "should work with :scope and class")) {
        page.setContent("<div class=\"apple\"></div><div class=\"apple selected\"></div>") catch {};
        const selected = page.locator(".apple").locator(":scope.selected");
        const c = selected.count() catch 0;
        checkCase(&passed, &failed, "should work with :scope and class", c == 1);
    }

    // 25. should absolutize relative selectors
    if (shouldRunCase(case_filter, "should absolutize relative selectors")) {
        page.setContent("<div><span>Hi</span></div>") catch {};
        let ok = evalOneEq(page, alloc, "div >> >span", "e => e.textContent", "Hi");
        const t = page.locator("div").locator(">span").textContent(alloc) catch "";
        defer alloc.free(t);
        ok = ok && std.mem.eql(u8, t, "Hi");
        ok = ok && evalOneEq(page, alloc, "div:has(> span)", "e => e.outerHTML", "<div><span>Hi</span></div>");
        ok = ok && evalNone(page, "div:has(> div)");
        checkCase(&passed, &failed, "should absolutize relative selectors", ok);
    }

    // 26. css on the handle should be relative
    if (shouldRunCase(case_filter, "css on the handle should be relative")) {
        page.setContent("<span class=\"find-me\" id=target1>1</span><div><span class=\"find-me\" id=target2>2</span></div>") catch {};
        let ok = evalOneEq(page, alloc, ".find-me", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, "div >> .find-me", "e => e.id", "target2");
        if (div := page.querySelector("div") catch null) {
            let mut_div = div;
            defer mut_div.dispose() catch {};
            if (sp := mut_div.querySelector(".find-me") catch null) {
                let mut_sp = sp;
                defer mut_sp.dispose() catch {};
                const id_s = mut_sp.getAttribute(alloc, "id") catch null;
                if (id_val := id_s) {
                    defer alloc.free(id_val);
                    ok = ok && std.mem.eql(u8, id_val, "target2");
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(&passed, &failed, "css on the handle should be relative", ok);
    }

    // 27. should use light DOM structure for child combinator with slotted content
    if (shouldRunCase(case_filter, "should use light DOM structure for child combinator with slotted content")) {
        page.setContent("<my-button><template shadowrootmode=\"open\"><button><slot></slot></button></template><div class=\"content\">Foo</div></my-button>") catch {};
        let ok = evalOneEq(page, alloc, "my-button > div", "e => e.className", "content");
        ok = ok && evalOneEq(page, alloc, "my-button > .content", "e => e.textContent", "Foo");
        checkCase(&passed, &failed, "should use light DOM structure for child combinator with slotted content", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
