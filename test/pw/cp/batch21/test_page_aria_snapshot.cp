// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-aria-snapshot.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions, AriaSnapshot, AriaSnapshotOptions } from "playwright";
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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_aria_snapshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_aria_snapshot] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

fn checkAriaYaml(
    page: *Page,
    alloc: std.mem.Allocator,
    passed: *u32,
    failed: *u32,
    name: []const u8,
    expected: []const u8,
) {
    let snap: AriaSnapshot = page.ariaSnapshot(alloc) catch |e| {
        std.debug.print("[page_aria_snapshot] FAIL: {s} (ariaSnapshot err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer snap.deinit();

    const raw_yaml = snap.toYamlString(alloc) catch |e| {
        std.debug.print("[page_aria_snapshot] FAIL: {s} (toYamlString err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer alloc.free(raw_yaml);

    const got = std.mem.trim(u8, raw_yaml, " \r\n\t");
    const exp = std.mem.trim(u8, expected, " \r\n\t");
    if (std.mem.eql(u8, got, exp)) {
        passed.* += 1;
        std.debug.print("[page_aria_snapshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        const max_len: usize = 160;
        const preview = if (got.len > max_len) got[0..max_len] else got;
        std.debug.print("[page_aria_snapshot] FAIL: {s} (got: {s})\n", .{ name, preview });
    }
}

fn checkLocatorAriaContains(
    page: *Page,
    selector: []const u8,
    alloc: std.mem.Allocator,
    passed: *u32,
    failed: *u32,
    name: []const u8,
    must_have: []const u8,
    must_not_have: []const u8,
) {
    let snap: AriaSnapshot = page.locator(selector).ariaSnapshot(alloc) catch |e| {
        std.debug.print("[page_aria_snapshot] FAIL: {s} (Locator.ariaSnapshot err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer snap.deinit();

    const yaml = snap.toYamlString(alloc) catch |e| {
        std.debug.print("[page_aria_snapshot] FAIL: {s} (toYamlString err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer alloc.free(yaml);

    const has_ok = must_have.len == 0 || std.mem.indexOf(u8, yaml, must_have) != null;
    const not_has_ok = must_not_have.len == 0 || std.mem.indexOf(u8, yaml, must_not_have) == null;
    checkCase(passed, failed, name, has_ok && not_has_ok, yaml);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19807);
    if (!srv.start()) {
        std.debug.print("[page_aria_snapshot] MiniHttpServer failed on port 19807\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_aria_snapshot] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_aria_snapshot] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should snapshot
    if (shouldRunCase(case_filter, "should snapshot")) {
        page.setContent("<h1>title</h1>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should snapshot", "- heading \"title\" [level=1]");
    }

    // 2. should snapshot list
    if (shouldRunCase(case_filter, "should snapshot list")) {
        page.setContent("<h1>title</h1><h1>title 2</h1>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot list",
            "- heading \"title\" [level=1]\n- heading \"title 2\" [level=1]",
        );
    }

    // 3. should snapshot list with accessible name
    if (shouldRunCase(case_filter, "should snapshot list with accessible name")) {
        page.setContent("<ul aria-label=\"my list\"><li>one</li><li>two</li></ul>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot list with accessible name",
            "- list \"my list\":\n  - listitem: one\n  - listitem: two",
        );
    }

    // 4. should snapshot complex
    if (shouldRunCase(case_filter, "should snapshot complex")) {
        page.setContent("<ul><li><a href='about:blank'>link</a></li></ul>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot complex",
            "- list:\n  - listitem:\n    - link \"link\":\n      - /url: about:blank",
        );
    }

    // 5. should allow text nodes
    if (shouldRunCase(case_filter, "should allow text nodes")) {
        page.setContent("<h1>Microsoft</h1><div>Open source projects and samples from Microsoft</div>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should allow text nodes",
            "- heading \"Microsoft\" [level=1]\n- text: Open source projects and samples from Microsoft",
        );
    }

    // 6. should snapshot details visibility
    if (shouldRunCase(case_filter, "should snapshot details visibility")) {
        page.setContent("<details><summary>Summary</summary><div>Details</div></details>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should snapshot details visibility", "- group: Summary");
    }

    // 7. should snapshot integration
    if (shouldRunCase(case_filter, "should snapshot integration")) {
        page.setContent(
            "<h1>Microsoft</h1><div>Open source projects and samples from Microsoft</div>" ++
            "<ul><li><details><summary>Verified</summary><div><div><p>We've verified that the organization <strong>microsoft</strong> controls the domain:</p><ul><li class=\"mb-1\"><strong>opensource.microsoft.com</strong></li></ul><div><a href=\"about: blank\">Learn more about verified organizations</a></div></div></div></details></li>" ++
            "<li><a href=\"about:blank\"><summary title=\"Label: GitHub Sponsor\">Sponsor</summary></a></li></ul>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot integration",
            "- heading \"Microsoft\" [level=1]\n" ++
            "- text: Open source projects and samples from Microsoft\n" ++
            "- list:\n" ++
            "  - listitem:\n" ++
            "    - group: Verified\n" ++
            "  - listitem:\n" ++
            "    - link \"Sponsor\":\n" ++
            "      - /url: about:blank",
        );
    }

    // 8. should support multiline text
    if (shouldRunCase(case_filter, "should support multiline text")) {
        page.setContent("<p>\n  Line 1\n  Line 2\n  Line 3\n</p>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should support multiline text", "- paragraph: Line 1 Line 2 Line 3");
    }

    // 9. should concatenate span text
    if (shouldRunCase(case_filter, "should concatenate span text")) {
        page.setContent("<span>One</span> <span>Two</span> <span>Three</span>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should concatenate span text", "- text: One Two Three");
    }

    // 10. should concatenate span text 2
    if (shouldRunCase(case_filter, "should concatenate span text 2")) {
        page.setContent("<span>One </span><span>Two </span><span>Three</span>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should concatenate span text 2", "- text: One Two Three");
    }

    // 11. should concatenate div text with spaces
    if (shouldRunCase(case_filter, "should concatenate div text with spaces")) {
        page.setContent("<div>One</div><div>Two</div><div>Three</div>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should concatenate div text with spaces", "- text: One Two Three");
    }

    // 12. should include pseudo in text
    if (shouldRunCase(case_filter, "should include pseudo in text")) {
        page.setContent(
            "<style>span:before{content:'world';}div:after{content:'bye';}</style>" ++
            "<a href=\"about:blank\"><span>hello</span><div>hello</div></a>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should include pseudo in text",
            "- link \"worldhello hellobye\":\n  - /url: about:blank",
        );
    }

    // 13. should not include hidden pseudo in text
    if (shouldRunCase(case_filter, "should not include hidden pseudo in text")) {
        page.setContent(
            "<style>span:before{content:'world';display:none;}div:after{content:'bye';visibility:hidden;}</style>" ++
            "<a href=\"about:blank\"><span>hello</span><div>hello</div></a>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should not include hidden pseudo in text",
            "- link \"hello hello\":\n  - /url: about:blank",
        );
    }

    // 14. should include new line for block pseudo
    if (shouldRunCase(case_filter, "should include new line for block pseudo")) {
        page.setContent(
            "<style>span:before{content:'world';display:block;}div:after{content:'bye';display:block;}</style>" ++
            "<a href=\"about:blank\"><span>hello</span><div>hello</div></a>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should include new line for block pseudo",
            "- link \"world hello hello bye\":\n  - /url: about:blank",
        );
    }

    // 15. should work with slots
    if (shouldRunCase(case_filter, "should work with slots")) {
        page.setContent(
            "<button><div>foo</div></button>" ++
            "<script>(() => { const c = document.querySelector('div'); const s = c.attachShadow({mode:'open'}); s.appendChild(document.createElement('slot')); })();</script>",
        ) catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should work with slots", "- button \"foo\"");
    }

    // 16. should snapshot inner text
    if (shouldRunCase(case_filter, "should snapshot inner text")) {
        page.setContent(
            "<div role=\"listitem\"><div><div><span title=\"a.test.ts\">a.test.ts</span></div><div><button title=\"Run\"></button><button title=\"Show source\"></button><button title=\"Watch\"></button></div></div></div>" ++
            "<div role=\"listitem\"><div><div><span title=\"snapshot\">snapshot</span></div><div class=\"ui-mode-list-item-time\">30ms</div><div><button title=\"Run\"></button><button title=\"Show source\"></button><button title=\"Watch\"></button></div></div></div>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot inner text",
            "- listitem:\n" ++
            "  - text: a.test.ts\n" ++
            "  - button \"Run\"\n" ++
            "  - button \"Show source\"\n" ++
            "  - button \"Watch\"\n" ++
            "- listitem:\n" ++
            "  - text: snapshot 30ms\n" ++
            "  - button \"Run\"\n" ++
            "  - button \"Show source\"\n" ++
            "  - button \"Watch\"",
        );
    }

    // 17. should include pseudo codepoints
    if (shouldRunCase(case_filter, "should include pseudo codepoints")) {
        * = page.goto("http://127.0.0.1:19807/empty.html", GotoOptions{}) catch {};
        page.setContent("<link href=\"codicon.css\" rel=\"stylesheet\" /><p class='codicon codicon-check'>hello</p>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should include pseudo codepoints", "- paragraph: \u{eab2}hello");
    }

    // 18. check aria-hidden text
    if (shouldRunCase(case_filter, "check aria-hidden text")) {
        page.setContent("<p><span>hello</span><span aria-hidden=\"true\">world</span></p>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "check aria-hidden text", "- paragraph: hello");
    }

    // 19. should ignore presentation and none roles
    if (shouldRunCase(case_filter, "should ignore presentation and none roles")) {
        page.setContent("<ul><li role='presentation'>hello</li><li role='none'>world</li></ul>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should ignore presentation and none roles", "- list: hello world");
    }

    // 20. should treat input value as text in templates, but not for checkbox/radio/file
    if (shouldRunCase(case_filter, "should treat input value as text in templates, but not for checkbox/radio/file")) {
        page.setContent("<input value='hello world'><input type=file><input type=checkbox checked><input type=radio checked>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should treat input value as text in templates, but not for checkbox/radio/file",
            "- textbox: hello world\n- button \"Choose File\"\n- checkbox [checked]\n- radio [checked]",
        );
    }

    // 21. should not use on as checkbox value
    if (shouldRunCase(case_filter, "should not use on as checkbox value")) {
        page.setContent("<input type='checkbox'><input type='radio'>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should not use on as checkbox value", "- checkbox\n- radio");
    }

    // 22. should respect aria-owns
    if (shouldRunCase(case_filter, "should respect aria-owns")) {
        page.setContent(
            "<a href='about:blank' aria-owns='input p'><div role='region'>Link 1</div></a>" ++
            "<a href='about:blank' aria-owns='input p'><div role='region'>Link 2</div></a>" ++
            "<input id='input' value='Value'><p id='p'>Paragraph</p>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should respect aria-owns",
            "- link \"Link 1 Value Paragraph\":\n" ++
            "  - /url: about:blank\n" ++
            "  - region: Link 1\n" ++
            "  - textbox: Value\n" ++
            "  - paragraph: Paragraph\n" ++
            "- link \"Link 2 Value Paragraph\":\n" ++
            "  - /url: about:blank\n" ++
            "  - region: Link 2",
        );
    }

    // 23. should be ok with circular ownership
    if (shouldRunCase(case_filter, "should be ok with circular ownership")) {
        page.setContent("<a href='about:blank' id='parent'><div role='region' aria-owns='parent'>Hello</div></a>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should be ok with circular ownership",
            "- link \"Hello\":\n  - /url: about:blank\n  - region: Hello",
        );
    }

    // 24. should escape yaml text in text nodes
    if (shouldRunCase(case_filter, "should escape yaml text in text nodes")) {
        page.setContent(
            "<details><summary>one: <a href=\"#\">link1</a> \"two <a href=\"#\">link2</a> 'three <a href=\"#\">link3</a> `four</summary></details>" ++
            "<ul><a href=\"#\">one</a>,<a href=\"#\">two</a>(<a href=\"#\">three</a>) {<a href=\"#\">four</a>} [<a href=\"#\">five</a>]</ul>" ++
            "<div>[Select all]</div>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should escape yaml text in text nodes",
            "- group:\n" ++
            "  - text: \"one:\"\n" ++
            "  - link \"link1\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \"\\\"two\"\n" ++
            "  - link \"link2\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \"'three\"\n" ++
            "  - link \"link3\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \"`four\"\n" ++
            "- list:\n" ++
            "  - link \"one\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \",\"\n" ++
            "  - link \"two\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: (\n" ++
            "  - link \"three\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \") {\"\n" ++
            "  - link \"four\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \"} [\"\n" ++
            "  - link \"five\":\n" ++
            "    - /url: \"#\"\n" ++
            "  - text: \"]\"\n" ++
            "- text: \"[Select all]\"",
        );
    }

    // 25. should normalize whitespace
    if (shouldRunCase(case_filter, "should normalize whitespace")) {
        page.setContent(
            "<details><summary> one  \n two <a href=\"#\"> link &nbsp;\n  1 </a> </summary></details>" ++
            "<input value='  hello   &nbsp; world '>" ++
            "<button>hello\u{00ad}\u{200b}world</button>",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should normalize whitespace",
            "- group:\n  - text: one two\n  - link \"link 1\":\n    - /url: \"#\"\n- textbox: hello world\n- button \"helloworld\"",
        );
    }

    // 26. should handle long strings
    if (shouldRunCase(case_filter, "should handle long strings")) {
        if (long_s := (alloc.alloc(u8, 10000) catch null)) {
            @memset(long_s, 'a');
            const html = std.fmt.allocPrint(alloc, "<a href='about:blank'><div role='region'>{s}</div></a>", .{long_s}) catch "";
            const exp = std.fmt.allocPrint(alloc, "- link:\n  - /url: about:blank\n  - region: {s}", .{long_s}) catch "";
            page.setContent(html) catch {};
            checkAriaYaml(page, alloc, &passed, &failed, "should handle long strings", exp);
        } else {
            checkCase(&passed, &failed, "should handle long strings", false, "OutOfMemory");
        }
    }

    // 27. should escape special yaml characters
    if (shouldRunCase(case_filter, "should escape special yaml characters")) {
        page.setContent(
            "<a href=\"#\">@hello</a>@hello" ++
            "<a href=\"#\">]hello</a>]hello" ++
            "<a href=\"#\">hello\n</a>" ++
            "hello\n<a href=\"#\">\n hello</a>\n hello" ++
            "<a href=\"#\">#hello</a>#hello",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should escape special yaml characters",
            "- link \"@hello\":\n  - /url: \"#\"\n- text: \"@hello\"\n" ++
            "- link \"]hello\":\n  - /url: \"#\"\n- text: \"]hello\"\n" ++
            "- link \"hello\":\n  - /url: \"#\"\n- text: hello\n" ++
            "- link \"hello\":\n  - /url: \"#\"\n- text: hello\n" ++
            "- link \"#hello\":\n  - /url: \"#\"\n- text: \"#hello\"",
        );
    }

    // 28. should escape special yaml values
    if (shouldRunCase(case_filter, "should escape special yaml values")) {
        page.setContent(
            "<a href=\"#\">true</a>False" ++
            "<a href=\"#\">NO</a>yes" ++
            "<a href=\"#\">y</a>N" ++
            "<a href=\"#\">on</a>Off" ++
            "<a href=\"#\">null</a>NULL" ++
            "<a href=\"#\">123</a>123" ++
            "<a href=\"#\">-1.2</a>-1.2" ++
            "<a href=\"#\">-</a>-" ++
            "<input type=text value=\"555\">",
        ) catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should escape special yaml values",
            "- link \"true\":\n  - /url: \"#\"\n- text: \"False\"\n" ++
            "- link \"NO\":\n  - /url: \"#\"\n- text: \"yes\"\n" ++
            "- link \"y\":\n  - /url: \"#\"\n- text: \"N\"\n" ++
            "- link \"on\":\n  - /url: \"#\"\n- text: \"Off\"\n" ++
            "- link \"null\":\n  - /url: \"#\"\n- text: \"NULL\"\n" ++
            "- link \"123\":\n  - /url: \"#\"\n- text: \"123\"\n" ++
            "- link \"-1.2\":\n  - /url: \"#\"\n- text: \"-1.2\"\n" ++
            "- link \"-\":\n  - /url: \"#\"\n- text: \"-\"\n" ++
            "- textbox: \"555\"",
        );
    }

    // 29. should not report textarea textContent
    if (shouldRunCase(case_filter, "should not report textarea textContent")) {
        page.setContent("<textarea>Before</textarea>") catch {};
        * = page.evaluate("document.querySelector('textarea').value = 'After'") catch "";
        checkAriaYaml(page, alloc, &passed, &failed, "should not report textarea textContent", "- textbox: After");
    }

    // 30. should not show visible children of hidden elements
    if (shouldRunCase(case_filter, "should not show visible children of hidden elements")) {
        page.setContent("<div style=\"visibility: hidden;\"><div style=\"visibility: visible;\"><button>Button</button></div></div>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should not show visible children of hidden elements", "");
    }

    // 31. should not show unhidden children of aria-hidden elements
    if (shouldRunCase(case_filter, "should not show unhidden children of aria-hidden elements")) {
        page.setContent("<div aria-hidden=\"true\"><div aria-hidden=\"false\"><button>Button</button></div></div>") catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should not show unhidden children of aria-hidden elements", "");
    }

    // 32. should snapshot placeholder when different from the name
    if (shouldRunCase(case_filter, "should snapshot placeholder when different from the name")) {
        page.setContent("<input placeholder=\"Placeholder\" aria-label=\"Label\">") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "should snapshot placeholder when different from the name",
            "- textbox \"Label\":\n  - /placeholder: Placeholder",
        );
    }

    // 33. match values both against regex and string
    if (shouldRunCase(case_filter, "match values both against regex and string")) {
        page.setContent("<a href=\"/auth?r=/\">Log in</a>") catch {};
        checkAriaYaml(
            page,
            alloc,
            &passed,
            &failed,
            "match values both against regex and string",
            "- link \"Log in\":\n  - /url: /auth?r=/",
        );
    }

    // 34. auto-waits the locator and does not include iframes
    if (shouldRunCase(case_filter, "auto-waits the locator and does not include iframes")) {
        page.setContent("<div id=\"target\">Hello<iframe srcdoc=\"<ul><li>Item 1</li><li>Item 2</li></ul>\"></iframe></div>") catch {};
        checkLocatorAriaContains(page, "#target", alloc, &passed, &failed, "auto-waits the locator and does not include iframes", "Hello", "Item 1");
    }

    // 35. should limit depth
    if (shouldRunCase(case_filter, "should limit depth")) {
        page.setContent("<ul id=\"target\"><li>item2</li><li><ul><li>item3</li></ul></li></ul>") catch {};
        if (yaml := page.locator("#target").ariaSnapshotWithOptions(alloc, AriaSnapshotOptions{ depth: 1 }) catch null) {
            defer alloc.free(yaml);
            const has_list = std.mem.indexOf(u8, yaml, "list") != null;
            const has_item2 = std.mem.indexOf(u8, yaml, "item2") != null;
            const no_item3 = std.mem.indexOf(u8, yaml, "item3") == null;
            checkCase(&passed, &failed, "should limit depth", has_list && has_item2 && no_item3, yaml);
        } else {
            checkCase(&passed, &failed, "should limit depth", false, "ariaSnapshotWithOptions failed");
        }
    }

    // 36. should snapshot a locator inside an iframe
    if (shouldRunCase(case_filter, "should snapshot a locator inside an iframe")) {
        page.setContent("<h1>Main Page</h1><iframe srcdoc=\"<ul><li>Item 1</li><li>Item 2</li></ul>\"></iframe>") catch {};
        if (frame_list := page.frames(alloc) catch null) {
            defer alloc.free(frame_list);
            if (frame_list.len < 2) {
                checkCase(&passed, &failed, "should snapshot a locator inside an iframe", false, "expected >= 2 frames");
            } else if (snap := frame_list[1].locator("ul").ariaSnapshot(alloc) catch null) {
                let s = snap;
                defer s.deinit();
                const yaml = s.toYamlString(alloc) catch "";
                defer alloc.free(yaml);
                const has_item1 = std.mem.indexOf(u8, yaml, "Item 1") != null;
                const has_item2 = std.mem.indexOf(u8, yaml, "Item 2") != null;
                checkCase(&passed, &failed, "should snapshot a locator inside an iframe", has_item1 && has_item2, yaml);
            } else {
                checkCase(&passed, &failed, "should snapshot a locator inside an iframe", false, "Locator.ariaSnapshot failed");
            }
        } else {
            checkCase(&passed, &failed, "should snapshot a locator inside an iframe", false, "page.frames failed");
        }
    }

    // 37. should include frames on frameset pages
    if (shouldRunCase(case_filter, "should include frames on frameset pages")) {
        * = page.goto("http://127.0.0.1:19807/frameset.html", GotoOptions{}) catch {};
        checkAriaYaml(page, alloc, &passed, &failed, "should include frames on frameset pages", "- iframe\n- iframe");
    }

    // 38. should snapshot a locator inside a frameset frame
    if (shouldRunCase(case_filter, "should snapshot a locator inside a frameset frame")) {
        * = page.goto("http://127.0.0.1:19807/frames/frameset.html", GotoOptions{}) catch {};
        if (snap := page.frameLocator("frame").locator("body").ariaSnapshot(alloc) catch null) {
            let s = snap;
            defer s.deinit();
            const yaml = s.toYamlString(alloc) catch "";
            defer alloc.free(yaml);
            const ok = std.mem.indexOf(u8, yaml, "Hi, I'm frame") != null;
            checkCase(&passed, &failed, "should snapshot a locator inside a frameset frame", ok, yaml);
        } else {
            checkCase(&passed, &failed, "should snapshot a locator inside a frameset frame", false, "FrameLocator.locator.ariaSnapshot failed");
        }
    }

    // 39. should snapshot with box from page
    if (shouldRunCase(case_filter, "should snapshot with box from page")) {
        page.setContent("<button>click</button>") catch {};
        const yaml = page.ariaSnapshotWithOptions(alloc, AriaSnapshotOptions{ boxes: true }) catch "";
        defer if (yaml.len > 0) alloc.free(yaml);
        const ok = std.mem.indexOf(u8, yaml, "button") != null && std.mem.indexOf(u8, yaml, "[box=") != null;
        checkCase(&passed, &failed, "should snapshot with box from page", ok, yaml);
    }

    // 40. should snapshot with box from locator
    if (shouldRunCase(case_filter, "should snapshot with box from locator")) {
        page.setContent("<button>click</button>") catch {};
        const yaml = page.locator("button").ariaSnapshotWithOptions(alloc, AriaSnapshotOptions{ boxes: true }) catch "";
        defer if (yaml.len > 0) alloc.free(yaml);
        const ok = std.mem.indexOf(u8, yaml, "button") != null && std.mem.indexOf(u8, yaml, "[box=") != null;
        checkCase(&passed, &failed, "should snapshot with box from locator", ok, yaml);
    }

    // 41. should not include box when option is omitted
    if (shouldRunCase(case_filter, "should not include box when option is omitted")) {
        page.setContent("<button>click</button>") catch {};
        let snap: AriaSnapshot = page.ariaSnapshot(alloc) catch {
            checkCase(&passed, &failed, "should not include box when option is omitted", false, "ariaSnapshot failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer snap.deinit();
        const yaml = snap.toYamlString(alloc) catch "";
        defer alloc.free(yaml);
        const ok = std.mem.indexOf(u8, yaml, "[box=") == null;
        checkCase(&passed, &failed, "should not include box when option is omitted", ok, "unexpected [box= in yaml");
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
