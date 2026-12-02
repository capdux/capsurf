import { chromium, Browser, Page, LaunchOptions, GotoOptions, LocatorOptions, WaitForOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[selectors_text] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_text] FAIL: {s}\n", .{name});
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
        std.debug.print("[selectors_text] MiniHttpServer failed on port {d}\n", .{http_port});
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
        std.debug.print("[selectors_text] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_text] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        page.setContent("<div>yo</div><div>ya</div><div>\nye  </div>") catch {};
        let ok = evalOneEq(page, alloc, "text=ya", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, "text=\"ya\"", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, "text=/^[ay]+$/", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, "text=/Ya/i", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, "text=ye", "e => e.outerHTML", "<div>\nye  </div>");

        page.setContent("<div> ye </div><div>ye</div>") catch {};
        ok = ok && evalOneEq(page, alloc, "text=\"ye\"", "e => e.outerHTML", "<div> ye </div>");
        const ye_first = page.getByText("ye", true).first().evaluate(alloc, "e => e.outerHTML") catch "";
        defer alloc.free(ye_first);
        ok = ok && std.mem.indexOf(u8, ye_first, "> ye </div>") != null;

        page.setContent("<div>yo<div>ya</div>hey<div>hey</div></div>") catch {};
        ok = ok && evalOneEq(page, alloc, "text=hey", "e => e.outerHTML", "<div>hey</div>");
        ok = ok && evalOneEq(page, alloc, "text=yo>>text=\"ya\"", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, "'yo'>>\"ya\"", "e => e.outerHTML", "<div>ya</div>");

        page.setContent("<div>a<br>b</div><div>a</div>") catch {};
        ok = ok && evalOneEq(page, alloc, "text=a", "e => e.outerHTML", "<div>a<br>b</div>");
        ok = ok && evalOneEq(page, alloc, "text=b", "e => e.outerHTML", "<div>a<br>b</div>");
        ok = ok && evalOneEq(page, alloc, "text=ab", "e => e.outerHTML", "<div>a<br>b</div>");
        ok = ok && evalNone(page, "text=abc");
        ok = ok && evalAllCount(page, alloc, "text=a", 2);
        ok = ok && evalAllCount(page, alloc, "text=b", 1);
        ok = ok && evalAllCount(page, alloc, "text=ab", 1);
        checkCase(&passed, &failed, "should work @smoke", ok);
    }

    // 2. should work with :text
    if (shouldRunCase(case_filter, "should work with :text")) {
        page.setContent("<div>yo</div><div>ya</div><div>\nHELLO   \n world  </div>") catch {};
        let ok = evalOneEq(page, alloc, ":text(\"ya\")", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, ":text-is(\"ya\")", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, ":text(\"y\")", "e => e.outerHTML", "<div>yo</div>");
        ok = ok && evalNone(page, ":text-is(\"Y\")");
        ok = ok && evalOneEq(page, alloc, ":text(\"hello world\")", "e => e.outerHTML", "<div>\nHELLO   \n world  </div>");
        ok = ok && evalOneEq(page, alloc, ":text-is(\"HELLO world\")", "e => e.outerHTML", "<div>\nHELLO   \n world  </div>");
        ok = ok && evalOneEq(page, alloc, ":text(\"lo wo\")", "e => e.outerHTML", "<div>\nHELLO   \n world  </div>");
        ok = ok && evalNone(page, ":text-is(\"lo wo\")");
        ok = ok && evalOneEq(page, alloc, ":text-matches(\"^[ay]+$\")", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalOneEq(page, alloc, ":text-matches(\"Y\", \"i\")", "e => e.outerHTML", "<div>yo</div>");
        ok = ok && evalNone(page, ":text-matches(\"^y$\")");
        checkCase(&passed, &failed, "should work with :text", ok);
    }

    // 3. should support empty string
    if (shouldRunCase(case_filter, "should support empty string")) {
        page.setContent("<div></div><div>ya</div><div>\nHELLO   \n world  </div>") catch {};
        let ok = evalOneEq(page, alloc, "div:text-is(\"\")", "e => e.outerHTML", "<div></div>");
        ok = ok && evalAllCount(page, alloc, "div:text-is(\"\")", 1);
        ok = ok && evalOneEq(page, alloc, "div:text(\"\")", "e => e.outerHTML", "<div></div>");
        ok = ok && evalAllCount(page, alloc, "div:text(\"\")", 3);
        ok = ok && evalOneEq(page, alloc, "div >> text=\"\"", "e => e.outerHTML", "<div></div>");
        ok = ok && evalAllCount(page, alloc, "div >> text=\"\"", 1);
        ok = ok && evalAllCount(page, alloc, "div >> text=/^$/", 1);
        ok = ok && evalAllCount(page, alloc, "div:text-matches(\"\")", 3);
        checkCase(&passed, &failed, "should support empty string", ok);
    }

    // 4. should work across nodes
    if (shouldRunCase(case_filter, "should work across nodes")) {
        page.setContent("<div id=target1>Hello<i>,</i> <span id=target2>world</span><b>!</b></div>") catch {};
        let ok = evalOneEq(page, alloc, ":text(\"Hello, world!\")", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, ":text(\"Hello\")", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, ":text(\"world\")", "e => e.id", "target2");
        ok = ok && evalAllCount(page, alloc, ":text(\"world\")", 1);
        ok = ok && evalNone(page, ":text(\"hello world\")");
        ok = ok && evalNone(page, "div:text(\"world\")");
        ok = ok && evalOneEq(page, alloc, "text=Hello, world!", "e => e.id", "target1");
        ok = ok && evalNone(page, ":text-is(\"Hello, world!\")");
        ok = ok && evalOneEq(page, alloc, ":text-is(\"Hello\")", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, ":text-is(\"world\")", "e => e.id", "target2");
        ok = ok && evalOneEq(page, alloc, ":text-matches(\".*\")", "e => e.nodeName", "I");
        ok = ok && evalOneEq(page, alloc, ":text-matches(\"world?\")", "e => e.id", "target2");
        checkCase(&passed, &failed, "should work across nodes", ok);
    }

    // 5. text-is() should ignore comments
    if (shouldRunCase(case_filter, "text-is() should ignore comments")) {
        page.setContent("<div id=me>hel<!-- comment -->lo\n  <!-- comment -->\n  world</div>") catch {};
        let ok = evalOneEq(page, alloc, ":text-is(\"hello world\")", "e => e.id", "me");
        const id1 = page.locator("div").filter(LocatorOptions{ has_text: "hello world" }).getAttribute(alloc, "id") catch null;
        if (v := id1) {
            defer alloc.free(v);
            ok = ok && std.mem.eql(u8, v, "me");
        } else {
            ok = false;
        }
        const id2 = page.getByText("hello world", true).getAttribute(alloc, "id") catch null;
        if (v := id2) {
            defer alloc.free(v);
            ok = ok && std.mem.eql(u8, v, "me");
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "text-is() should ignore comments", ok);
    }

    // 6. should work with text nodes in quoted mode
    if (shouldRunCase(case_filter, "should work with text nodes in quoted mode")) {
        page.setContent("<div id=target1>Hello<span id=target2>wo  rld  </span>  Hi again  </div>") catch {};
        let ok = evalOneEq(page, alloc, "text=\"Hello\"", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, "text=\"Hi again\"", "e => e.id", "target1");
        ok = ok && evalOneEq(page, alloc, "text=\"wo rld\"", "e => e.id", "target2");
        ok = ok && evalNone(page, "text=\"Hellowo rld Hi again\"");
        ok = ok && evalNone(page, "text=\"again\"");
        ok = ok && evalNone(page, "text=\"hi again\"");
        ok = ok && evalOneEq(page, alloc, "text=hi again", "e => e.id", "target1");
        checkCase(&passed, &failed, "should work with text nodes in quoted mode", ok);
    }

    // 7. should clear caches
    if (shouldRunCase(case_filter, "should clear caches")) {
        page.setContent("<div id=target1>text</div><div id=target2>text</div>") catch {};
        let ok = evalOneEq(page, alloc, "text=text", "e => e.id", "target1");
        * = page.evaluate("document.querySelector('#target1').textContent = 'foo'") catch "";
        ok = ok && evalOneEq(page, alloc, "text=text", "e => e.id", "target2");
        * = page.evaluate("document.querySelector('#target1').textContent = 'text'") catch "";
        ok = ok && evalAllCount(page, alloc, "text=text", 2);
        * = page.evaluate("document.querySelector('#target1').textContent = 'foo'") catch "";
        ok = ok && evalAllCount(page, alloc, "text=text", 1);
        checkCase(&passed, &failed, "should clear caches", ok);
    }

    // 8. should work with :has-text
    if (shouldRunCase(case_filter, "should work with :has-text")) {
        page.setContent("<input id=input2><div id=div1><span>  Find me  </span>or<wrap><span id=span2>maybe me  </span></wrap><div><input id=input1></div></div>") catch {};
        let ok = evalOneEq(page, alloc, ":has-text(\"find me\")", "e => e.tagName", "HTML");
        ok = ok && evalOneEq(page, alloc, "span:has-text(\"find me\")", "e => e.outerHTML", "<span>  Find me  </span>");
        ok = ok && evalOneEq(page, alloc, "div:has-text(\"find me\")", "e => e.id", "div1");
        ok = ok && evalOneEq(page, alloc, "div:has-text(\"find me\") input", "e => e.id", "input1");
        ok = ok && evalOneEq(page, alloc, ":has-text(\"find me\") input", "e => e.id", "input2");
        ok = ok && evalNone(page, "div:has-text(\"find noone\")");
        ok = ok && evalAllEq(page, alloc, ":is(div,span):has-text(\"maybe\")", "els => els.map(e => e.id).join(';')", "div1;span2");
        ok = ok && evalOneEq(page, alloc, "div:has-text(\"find me\") span:has-text(\"maybe me\")", "e => e.id", "span2");
        checkCase(&passed, &failed, "should work with :has-text", ok);
    }

    // 9. should work with large DOM
    if (shouldRunCase(case_filter, "should work with large DOM")) {
        * = page.evaluate(
            "(() => { let id = 0; const next = (tag) => { const e = document.createElement(tag); const eid = ++id; e.textContent = 'id' + eid; e.id = 'id' + eid; return e; }; const generate = (depth) => { const div = next('div'); div.appendChild(next('span')); div.appendChild(next('span')); if (depth > 0) { div.appendChild(generate(depth - 1)); div.appendChild(generate(depth - 1)); } return div; }; document.body.innerHTML = ''; document.body.appendChild(generate(6)); })()",
        ) catch "";
        const sels: [7][]const u8 = [
            ":has-text(\"id18\")",
            ":has-text(\"id\")",
            ":text(\"id18\")",
            ":text(\"id\")",
            "text=id18",
            "text=id",
            "#id18",
        ];
        let ok = true;
        for (sel of sels) {
            const c = page.locator(sel).evaluateAll(alloc, "els => els.length") catch {
                ok = false;
                break;
            };
            alloc.free(c);
        }
        checkCase(&passed, &failed, "should work with large DOM", ok);
    }

    // 10. should be case sensitive if quotes are specified
    if (shouldRunCase(case_filter, "should be case sensitive if quotes are specified")) {
        page.setContent("<div>yo</div><div>ya</div><div>\nye  </div>") catch {};
        let ok = evalOneEq(page, alloc, "text=yA", "e => e.outerHTML", "<div>ya</div>");
        ok = ok && evalNone(page, "text=\"yA\"");
        ok = ok && evalNone(page, "text= \"ya\"");
        checkCase(&passed, &failed, "should be case sensitive if quotes are specified", ok);
    }

    // 11. should search for a substring without quotes
    if (shouldRunCase(case_filter, "should search for a substring without quotes")) {
        page.setContent("<div>textwithsubstring</div>") catch {};
        let ok = evalOneEq(page, alloc, "text=with", "e => e.outerHTML", "<div>textwithsubstring</div>");
        ok = ok && evalNone(page, "text=\"with\"");
        checkCase(&passed, &failed, "should search for a substring without quotes", ok);
    }

    // 12. should skip head, script and style
    if (shouldRunCase(case_filter, "should skip head, script and style")) {
        page.setContent("<head><title>title</title><script>var script</script><style>.style {}</style></head><body><script>var script</script><style>.style {}</style><div>title script style</div></body>") catch {};
        let ok = evalOneEq(page, alloc, "text=title", "e => e.nodeName", "DIV");
        ok = ok && evalOneEq(page, alloc, "text=script", "e => e.nodeName", "DIV");
        ok = ok && evalOneEq(page, alloc, "text=style", "e => e.nodeName", "DIV");
        checkCase(&passed, &failed, "should skip head, script and style", ok);
    }

    // 13. should match input[type=button|submit|reset]
    if (shouldRunCase(case_filter, "should match input[type=button|submit|reset]")) {
        page.setContent("<input type=\"submit\" value=\"hello\"><input type=\"button\" value=\"world\"><input type=\"reset\" value=\"clear\">") catch {};
        let ok = evalOneEq(page, alloc, "text=hello", "e => e.outerHTML", "<input type=\"submit\" value=\"hello\">");
        ok = ok && evalOneEq(page, alloc, "text=world", "e => e.outerHTML", "<input type=\"button\" value=\"world\">");
        ok = ok && evalOneEq(page, alloc, "text=clear", "e => e.outerHTML", "<input type=\"reset\" value=\"clear\">");
        checkCase(&passed, &failed, "should match input[type=button|submit|reset]", ok);
    }

    // 14. should work for open shadow roots
    if (shouldRunCase(case_filter, "should work for open shadow roots")) {
        * = page.goto(ds_url, GotoOptions{}) catch {};
        let ok = evalOneEq(page, alloc, "text=root1", "e => e.textContent", "Hello from root1");
        ok = ok && evalOneEq(page, alloc, "text=root2", "e => e.textContent", "Hello from root2");
        ok = ok && evalOneEq(page, alloc, "text=root3", "e => e.textContent", "Hello from root3");
        ok = ok && evalOneEq(page, alloc, "#root1 >> text=from root3", "e => e.textContent", "Hello from root3");
        ok = ok && evalOneEq(page, alloc, "#target >> text=from root2", "e => e.textContent", "Hello from root2");
        checkCase(&passed, &failed, "should work for open shadow roots", ok);
    }

    // 15. should prioritize light dom over shadow dom in the same parent
    if (shouldRunCase(case_filter, "should prioritize light dom over shadow dom in the same parent")) {
        page.setContent("") catch {};
        * = page.evaluate(
            "(() => { const div = document.createElement('div'); document.body.appendChild(div); div.attachShadow({ mode: 'open' }); const s = document.createElement('span'); s.textContent = 'Hello from shadow'; div.shadowRoot.appendChild(s); const l = document.createElement('span'); l.textContent = 'Hello from light'; div.appendChild(l); })()",
        ) catch "";
        const ok = evalOneEq(page, alloc, "div >> text=Hello", "e => e.textContent", "Hello from light");
        checkCase(&passed, &failed, "should prioritize light dom over shadow dom in the same parent", ok);
    }

    // 16. should waitForSelector with distributed elements
    if (shouldRunCase(case_filter, "should waitForSelector with distributed elements")) {
        page.setContent("") catch {};
        * = page.evaluate(
            "(() => { const div = document.createElement('div'); document.body.appendChild(div); div.attachShadow({ mode: 'open' }); const s = document.createElement('span'); s.textContent = 'Hello from shadow'; div.shadowRoot.appendChild(s); div.shadowRoot.appendChild(document.createElement('slot')); const l = document.createElement('span'); l.textContent = 'Hello from light'; div.appendChild(l); })()",
        ) catch "";
        let ok = false;
        if (loc := page.waitForSelector("div >> text=Hello", WaitForOptions{ timeout_ms: 2000 }) catch null) {
            const t = loc.textContent(alloc) catch "";
            defer alloc.free(t);
            ok = std.mem.eql(u8, t, "Hello from light");
        }
        checkCase(&passed, &failed, "should waitForSelector with distributed elements", ok);
    }

    // 17. should match root after >>
    if (shouldRunCase(case_filter, "should match root after >>")) {
        page.setContent("<section>test</section>") catch {};
        let ok = (page.locator("css=section >> text=test").count() catch 0) == 1;
        ok = ok && ((page.locator("text=test >> text=test").count() catch 0) == 1);
        checkCase(&passed, &failed, "should match root after >>", ok);
    }

    // 18. should match root after >> with *
    if (shouldRunCase(case_filter, "should match root after >> with *")) {
        page.setContent("<button> hello world </button> <button> hellow <span> world </span> </button>") catch {};
        const ok = evalAllCount(page, alloc, "*css=button >> text=hello >> text=world", 2);
        checkCase(&passed, &failed, "should match root after >> with *", ok);
    }

    // 19. should work with leading and trailing spaces
    if (shouldRunCase(case_filter, "should work with leading and trailing spaces")) {
        page.setContent("<button> Add widget </button>") catch {};
        let ok = page.locator("text=Add widget").isVisible() catch false;
        ok = ok && (page.locator("text= Add widget ").isVisible() catch false);
        checkCase(&passed, &failed, "should work with leading and trailing spaces", ok);
    }

    // 20. should work with unpaired quotes when not at the start
    if (shouldRunCase(case_filter, "should work with unpaired quotes when not at the start")) {
        page.setContent("<div>hello\"world<span>yay</span></div><div>hello'world<span>nay</span></div><div>hello`world<span>oh</span></div><div>hello`world<span>oh2</span></div>") catch {};
        let ok = evalOneEq(page, alloc, "text=lo\" >> span", "e => e.outerHTML", "<span>yay</span>");
        ok = ok && evalOneEq(page, alloc, "text=lo'wor >> span", "e => e.outerHTML", "<span>nay</span>");
        ok = ok && evalOneEq(page, alloc, "text=ello`wor >> span", "e => e.outerHTML", "<span>oh</span>");
        const t0 = page.locator("text=ello`wor").locator("span").first().textContent(alloc) catch "";
        defer alloc.free(t0);
        const t1 = page.locator("text=ello`wor").locator("span").nth(1).textContent(alloc) catch "";
        defer alloc.free(t1);
        ok = ok && std.mem.eql(u8, t0, "oh") && std.mem.eql(u8, t1, "oh2");
        checkCase(&passed, &failed, "should work with unpaired quotes when not at the start", ok);
    }

    // 21. should work with paired quotes in the middle of selector
    if (shouldRunCase(case_filter, "should work with paired quotes in the middle of selector")) {
        page.setContent("<div>pattern \"^-?\\d+$\"</div>") catch {};
        let ok = page.locator("div >> text=pattern \"^-?\\d+$\"").isVisible() catch false;
        ok = ok && (page.locator("div >> text=pattern \"^-?\\d+$\"").isVisible() catch false);
        checkCase(&passed, &failed, "should work with paired quotes in the middle of selector", ok);
    }

    // 22. hasText and internal:text should match full node text in strict mode
    if (shouldRunCase(case_filter, "hasText and internal:text should match full node text in strict mode")) {
        page.setContent("<div id=div1>hello<span>world</span></div><div id=div2>hello</div>") catch {};
        let ok = true;
        if (id_opt := page.getByText("helloworld", true).getAttribute(alloc, "id") catch null) {
            defer alloc.free(id_opt);
            ok = ok && std.mem.eql(u8, id_opt, "div1");
        } else {
            ok = false;
        }
        if (id_opt := page.getByText("hello", true).getAttribute(alloc, "id") catch null) {
            defer alloc.free(id_opt);
            ok = ok && std.mem.eql(u8, id_opt, "div2");
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "hasText and internal:text should match full node text in strict mode", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
