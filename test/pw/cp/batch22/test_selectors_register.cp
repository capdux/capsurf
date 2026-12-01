// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/selectors-register.spec.ts
import { chromium, selectors, Browser, Page, LaunchOptions, GotoOptions } from "playwright";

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
        std.debug.print("[selectors_register] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_register] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[selectors_register] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_register] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    const text_modify_script = "() => ({ query(root, selector) { const result = root.querySelector(selector); if (result) void Promise.resolve().then(() => result.textContent = 'modified'); return result; }, queryAll(root, selector) { const result = Array.from(root.querySelectorAll(selector)); for (const e of result) void Promise.resolve().then(() => e.textContent = 'modified'); return result; } })";

    // 1. textContent should be atomic
    if (shouldRunCase(case_filter, "textContent should be atomic")) {
        selectors.register("textContent", text_modify_script) catch {};
        * = page.goto("data:text/html,<div>Hello</div>", GotoOptions{}) catch {};
        const tc = page.textContent(alloc, "textContent=div") catch "";
        const ev = page.evaluate("document.querySelector('div').textContent") catch "";
        const ok = std.mem.eql(u8, tc, "Hello") && std.mem.indexOf(u8, ev, "modified") != null;
        checkCase(&passed, &failed, "textContent should be atomic", ok, "atomic textContent mismatch");
    }

    // 2. innerText should be atomic
    if (shouldRunCase(case_filter, "innerText should be atomic")) {
        selectors.register("innerText", text_modify_script) catch {};
        * = page.goto("data:text/html,<div>Hello</div>", GotoOptions{}) catch {};
        const tc = page.innerText(alloc, "innerText=div") catch "";
        const ev = page.evaluate("document.querySelector('div').innerText") catch "";
        const ok = std.mem.eql(u8, tc, "Hello") && std.mem.indexOf(u8, ev, "modified") != null;
        checkCase(&passed, &failed, "innerText should be atomic", ok, "atomic innerText mismatch");
    }

    // 3. innerHTML should be atomic
    if (shouldRunCase(case_filter, "innerHTML should be atomic")) {
        selectors.register("innerHTML", text_modify_script) catch {};
        * = page.goto("data:text/html,<div>Hello<span>world</span></div>", GotoOptions{}) catch {};
        const tc = page.innerHTML(alloc, "innerHTML=div") catch "";
        const ev = page.evaluate("document.querySelector('div').innerHTML") catch "";
        const ok = std.mem.eql(u8, tc, "Hello<span>world</span>") && std.mem.indexOf(u8, ev, "modified") != null;
        checkCase(&passed, &failed, "innerHTML should be atomic", ok, "atomic innerHTML mismatch");
    }

    // 4. getAttribute should be atomic
    if (shouldRunCase(case_filter, "getAttribute should be atomic")) {
        const attr_script = "() => ({ query(root, selector) { const result = root.querySelector(selector); if (result) void Promise.resolve().then(() => result.setAttribute('foo', 'modified')); return result; }, queryAll(root, selector) { const result = Array.from(root.querySelectorAll(selector)); for (const e of result) void Promise.resolve().then(() => e.setAttribute('foo', 'modified')); return result; } })";
        selectors.register("getAttribute", attr_script) catch {};
        * = page.goto("data:text/html,<div foo=hello></div>", GotoOptions{}) catch {};
        const attr_opt = page.getAttribute(alloc, "getAttribute=div", "foo") catch null;
        const ev = page.evaluate("document.querySelector('div').getAttribute('foo')") catch "";
        let ok = false;
        if (v := attr_opt) {
            ok = std.mem.eql(u8, v, "hello") && std.mem.indexOf(u8, ev, "modified") != null;
        }
        checkCase(&passed, &failed, "getAttribute should be atomic", ok, "atomic getAttribute mismatch");
    }

    // 5. isVisible should be atomic
    if (shouldRunCase(case_filter, "isVisible should be atomic")) {
        const vis_script = "() => ({ query(root, selector) { const result = root.querySelector(selector); if (result) void Promise.resolve().then(() => result.style.display = 'none'); return result; }, queryAll(root, selector) { const result = Array.from(root.querySelectorAll(selector)); for (const e of result) void Promise.resolve().then(() => e.style.display = 'none'); return result; } })";
        selectors.register("isVisible", vis_script) catch {};
        * = page.goto("data:text/html,<div>Hello</div>", GotoOptions{}) catch {};
        const vis = page.isVisible("isVisible=div") catch false;
        const ev = page.evaluate("document.querySelector('div').style.display") catch "";
        const ok = vis && std.mem.indexOf(u8, ev, "none") != null;
        checkCase(&passed, &failed, "isVisible should be atomic", ok, "atomic isVisible mismatch");
    }

    // 6. should take java-style string
    if (shouldRunCase(case_filter, "should take java-style string")) {
        const obj_script = "{ query(root, selector) { return root.querySelector(selector); }, queryAll(root, selector) { return root.querySelectorAll(selector); } }";
        selectors.register("objectLiteral", obj_script) catch {};
        * = page.goto("data:text/html,<div>Hello</div>", GotoOptions{}) catch {};
        const tc = page.textContent(alloc, "objectLiteral=div") catch "";
        const ok = std.mem.eql(u8, tc, "Hello");
        checkCase(&passed, &failed, "should take java-style string", ok, "objectLiteral selector mismatch");
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
