// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/frame-evaluate.spec.ts
import { chromium, Browser, Page, Frame, LaunchOptions, GotoOptions } from "playwright";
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
        std.debug.print("[frame_evaluate] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[frame_evaluate] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

fn attachFrame(alloc: std.mem.Allocator, page: *Page, frame_id: []const u8, url: []const u8): bool {
    const js = std.fmt.allocPrint(
        alloc,
        "(() => {{ const f = document.createElement('iframe'); f.id = '{s}'; f.name = '{s}'; f.src = '{s}'; document.body.appendChild(f); return true; }})()",
        .{ frame_id, frame_id, url },
    ) catch return false;
    defer alloc.free(js);
    * = page.evaluate(js) catch return false;
    return true;
}

fn detachFrame(alloc: std.mem.Allocator, page: *Page, frame_id: []const u8): bool {
    const js = std.fmt.allocPrint(
        alloc,
        "(() => {{ const f = document.getElementById('{s}'); if (f) f.remove(); return true; }})()",
        .{frame_id},
    ) catch return false;
    defer alloc.free(js);
    * = page.evaluate(js) catch return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv1 = MiniHttpServer.init(19845);
    if (!srv1.start()) {
        std.debug.print("[frame_evaluate] MiniHttpServer failed on port 19845\n", .{});
        return SuiteResult{};
    }
    defer srv1.stop();

    let srv2 = MiniHttpServer.init(19846);
    if (!srv2.start()) {
        std.debug.print("[frame_evaluate] MiniHttpServer failed on port 19846\n", .{});
        return SuiteResult{};
    }
    defer srv2.stop();

    const empty_url = "http://127.0.0.1:19845/empty.html";
    const one_frame_url = "http://127.0.0.1:19845/frames/one-frame.html";
    const cross_empty_url = "http://127.0.0.1:19846/empty.html";

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[frame_evaluate] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[frame_evaluate] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should have different execution contexts
    if (shouldRunCase(case_filter, "should have different execution contexts")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachFrame(alloc, page, "frame1", empty_url);
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "should have different execution contexts", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        ok = ok && frames.len == 2;
        if (frames.len == 2) {
            * = frames[0].evaluate("window['FOO'] = 'foo'") catch { ok = false; };
            * = frames[1].evaluate("window['FOO'] = 'bar'") catch { ok = false; };
            const r0 = frames[0].evaluate("window['FOO']") catch "";
            const r1 = frames[1].evaluate("window['FOO']") catch "";
            ok = ok && std.mem.indexOf(u8, r0, "foo") != null && std.mem.indexOf(u8, r1, "bar") != null;
        }
        checkCase(&passed, &failed, "should have different execution contexts", ok, "execution context mismatch");
    }

    // 2. should have correct execution contexts @smoke
    if (shouldRunCase(case_filter, "should have correct execution contexts")) {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "should have correct execution contexts", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        ok = ok && frames.len == 2;
        if (frames.len == 2) {
            const r0 = frames[0].evaluate("document.body.textContent.trim()") catch "ERR";
            const r1 = frames[1].evaluate("document.body.textContent.trim()") catch "ERR";
            ok = ok && std.mem.indexOf(u8, r1, "Hi, I'm frame") != null;
            * = r0;
        }
        checkCase(&passed, &failed, "should have correct execution contexts", ok, "textContent mismatch");
    }

    // 3. should execute after cross-site navigation
    if (shouldRunCase(case_filter, "should execute after cross-site navigation")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const mf = page.mainFrame() catch {
            checkCase(&passed, &failed, "should execute after cross-site navigation", false, "mainFrame() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        const r1 = mf.evaluate("window.location.href") catch "";
        ok = ok && std.mem.indexOf(u8, r1, "19845") != null;
        * = page.goto(cross_empty_url, GotoOptions{}) catch { ok = false; };
        const r2 = mf.evaluate("window.location.href") catch "";
        ok = ok && std.mem.indexOf(u8, r2, "19846") != null;
        checkCase(&passed, &failed, "should execute after cross-site navigation", ok, "cross-site url mismatch");
    }

    // 4. should allow cross-frame element handles
    if (shouldRunCase(case_filter, "should allow cross-frame element handles")) {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const mf = page.mainFrame() catch {
            checkCase(&passed, &failed, "should allow cross-frame element handles", false, "mainFrame() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        const children = mf.childFrames();
        ok = ok && children.len >= 1;
        if (children.len >= 1) {
            const body_opt = children[0].querySelector("body") catch null;
            if (body_h := body_opt) {
                const html = body_h.innerHTML(alloc) catch "";
                ok = ok && std.mem.indexOf(u8, html, "Hi, I'm frame") != null;
            } else {
                ok = false;
            }
        }
        checkCase(&passed, &failed, "should allow cross-frame element handles", ok, "child frame body query failed");
    }

    // 5. should throw for detached frames
    if (shouldRunCase(case_filter, "should throw for detached frames")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachFrame(alloc, page, "frame_det", empty_url);
        const f1_opt = page.frameByName("frame_det");
        ok = ok && detachFrame(alloc, page, "frame_det");
        if (f1 := f1_opt) {
            let threw = false;
            * = f1.evaluate("7 * 8") catch { threw = true; };
            ok = ok && threw;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should throw for detached frames", ok, "expected detached frame error");
    }

    // 6. should be isolated between frames
    if (shouldRunCase(case_filter, "should be isolated between frames")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachFrame(alloc, page, "frame_iso", empty_url);
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "should be isolated between frames", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        ok = ok && frames.len == 2;
        if (frames.len == 2) {
            * = frames[0].evaluate("window['a'] = 1") catch { ok = false; };
            * = frames[1].evaluate("window['a'] = 2") catch { ok = false; };
            const a1 = frames[0].evaluate("window['a']") catch "";
            const a2 = frames[1].evaluate("window['a']") catch "";
            ok = ok && std.mem.indexOf(u8, a1, "1") != null && std.mem.indexOf(u8, a2, "2") != null;
        }
        checkCase(&passed, &failed, "should be isolated between frames", ok, "frame isolation failed");
    }

    // 7. should work in iframes that failed initial navigation
    if (shouldRunCase(case_filter, "should work in iframes that failed initial navigation")) {
        let ok = true;
        page.setContent("<meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'none';\"><iframe src='javascript:\"\"'></iframe>") catch { ok = false; };
        * = page.evaluate("(() => { const iframe = document.querySelector('iframe'); if (iframe && iframe.contentDocument) { const div = iframe.contentDocument.createElement('div'); iframe.contentDocument.body.appendChild(div); } return true; })()") catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "should work in iframes that failed initial navigation", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        ok = ok && frames.len >= 2;
        if (frames.len >= 2) {
            const href = frames[1].evaluate("window.location.href") catch "";
            ok = ok && std.mem.indexOf(u8, href, "about:blank") != null;
            const div_opt = frames[1].querySelector("div") catch null;
            ok = ok && (div_opt != null);
        }
        checkCase(&passed, &failed, "should work in iframes that failed initial navigation", ok, "iframe failed initial nav check failed");
    }

    // 8. should work in iframes that interrupted initial javascript url navigation
    if (shouldRunCase(case_filter, "should work in iframes that interrupted initial javascript url navigation")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("(() => { const iframe = document.createElement('iframe'); iframe.src = 'javascript:\"\"'; document.body.appendChild(iframe); iframe.contentDocument.open(); iframe.contentDocument.write('<div>hello</div>'); iframe.contentDocument.close(); return true; })()") catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "should work in iframes that interrupted initial javascript url navigation", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        ok = ok && frames.len >= 2;
        if (frames.len >= 2) {
            const top_href = frames[1].evaluate("window.top.location.href") catch "";
            ok = ok && std.mem.indexOf(u8, top_href, "empty.html") != null;
            const div_opt = frames[1].querySelector("div") catch null;
            ok = ok && (div_opt != null);
        }
        checkCase(&passed, &failed, "should work in iframes that interrupted initial javascript url navigation", ok, "interrupted js url iframe check failed");
    }

    // 9. evaluateHandle should work
    if (shouldRunCase(case_filter, "evaluateHandle should work")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const mf = page.mainFrame() catch {
            checkCase(&passed, &failed, "evaluateHandle should work", false, "mainFrame() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        const wh_opt = mf.evaluateHandle("window") catch null;
        ok = ok && (wh_opt != null);
        checkCase(&passed, &failed, "evaluateHandle should work", ok, "evaluateHandle returned null");
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
