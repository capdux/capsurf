import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, Response, AriaSnapshot, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn usleep(usec: u32): i32;
}

fn fetchAriaSnapshot(page: *Page, alloc: std.mem.Allocator): AriaSnapshot! {
    let snap = AriaSnapshot.init(alloc);
    let frame_buf: [65536]u8 = undefined;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "Accessibility.getFullAXTree", "{\"depth\":-1}", &frame_buf) catch return snap;
    const resp = page.endpoint.takeResponse(cmd_id) orelse return snap;
    if (resp.is_error) return snap;

    const raw = resp.result_json;
    const nodes_pos = std.mem.indexOf(u8, raw, "\"nodes\"") orelse return snap;
    const arr_start = std.mem.indexOfScalarPos(u8, raw, nodes_pos, '[') orelse return snap;
    let i: usize = arr_start + 1;
    let depth: i32 = 0;
    let obj_start: usize = 0;
    let in_str = false;
    let esc = false;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        if (esc) {
            esc = false;
            continue;
        }
        if (in_str) {
            if (ch == '\\') {
                esc = true;
            } else if (ch == '"') {
                in_str = false;
            }
            continue;
        }
        if (ch == '"') {
            in_str = true;
        } else if (ch == '{') {
            if (depth == 0) obj_start = i;
            depth += 1;
        } else if (ch == '}') {
            depth -= 1;
            if (depth == 0) {
                snap.addFromCdpAxNodeJson(raw[obj_start .. i + 1]) catch {};
            }
        } else if (ch == ']' && depth == 0) {
            break;
        }
    }
    return snap;
}

fn countOccurrences(haystack: []const u8, needle: []const u8): usize {
    let count: usize = 0;
    let pos: usize = 0;
    while (idx := std.mem.indexOfPos(u8, haystack, pos, needle)) {
        count += 1;
        pos = idx + needle.len;
    }
    return count;
}

fn getFrameTreeLen(page: *Page, buf: []u8): usize {
    let send_buf: [256]u8 = undefined;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "Page.getFrameTree", "{}", &send_buf) catch return 0;
    const resp = page.endpoint.takeResponse(cmd_id) orelse return 0;
    if (resp.is_error) return 0;
    const n = @min(resp.result_json.len, buf.len);
    @memcpy(buf[0..n], resp.result_json[0..n]);
    return n;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[aria_ai_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[aria_ai_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[aria_ai_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let one_buf: [128]u8 = undefined;
    const one_url = std.fmt.bufPrint(&one_buf, "http://127.0.0.1:{d}/one.html", .{http_port}) catch return false;
    let two_buf: [128]u8 = undefined;
    const two_url = std.fmt.bufPrint(&two_buf, "http://127.0.0.1:{d}/two.html", .{http_port}) catch return false;
    let nested_buf: [128]u8 = undefined;
    const nested_url = std.fmt.bufPrint(&nested_buf, "http://127.0.0.1:{d}/frames/nested-frames.html", .{http_port}) catch return false;
    let fs_buf: [128]u8 = undefined;
    const frameset_url = std.fmt.bufPrint(&fs_buf, "http://127.0.0.1:{d}/frames/frameset.html", .{http_port}) catch return false;
    let fsi_buf: [128]u8 = undefined;
    const fsi_url = std.fmt.bufPrint(&fsi_buf, "http://127.0.0.1:{d}/frames/frameset-with-iframe.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[aria_ai_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[aria_ai_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should generate ariaSnapshot for buttons and update on DOM mutation
    {
        let ok = true;
        page.setContent("<button>One</button><button>Two</button><button>Three</button>") catch { ok = false; };
        if (ok) {
            let snap = fetchAriaSnapshot(page, alloc) catch { ok = false; return false; };
            defer snap.deinit();
            const yaml = snap.toYamlString(alloc) catch { ok = false; return false; };
            defer alloc.free(yaml);
            if (snap.count() == 0 || std.mem.indexOf(u8, yaml, "One") == null) {
                std.debug.print("[aria_ai_pending] case1 count={d} yaml={s}\n", .{ snap.count(), yaml });
                ok = false;
            }
        }
        if (ok) {
            * = page.evaluate("document.querySelectorAll('button')[1].textContent = 'Not Two'") catch { ok = false; };
            let snap2 = fetchAriaSnapshot(page, alloc) catch { ok = false; return false; };
            defer snap2.deinit();
            const yaml2 = snap2.toYamlString(alloc) catch { ok = false; return false; };
            defer alloc.free(yaml2);
            if (snap2.count() == 0 || std.mem.indexOf(u8, yaml2, "Not Two") == null) {
                std.debug.print("[aria_ai_pending] case1b count={d} yaml={s}\n", .{ snap2.count(), yaml2 });
                ok = false;
            }
        }
        checkCase(&passed, &failed, "1. should generate ariaSnapshot for buttons", ok);
    }

    // 2. should list iframes and inspect child frame
    {
        let ok = true;
        page.setContent("<h1>Hello</h1><iframe name='foo' src='data:text/html,<h1>World</h1>'></iframe>") catch { ok = false; };
        * = usleep(50_000);
        if (ok) {
            let snap = fetchAriaSnapshot(page, alloc) catch { ok = false; return false; };
            defer snap.deinit();
            if (snap.count() == 0) {
                std.debug.print("[aria_ai_pending] case2 snap.count() == 0\n", .{});
                ok = false;
            }
        }
        if (ok) {
            let ft_buf: [8192]u8 = undefined;
            const ft_len = getFrameTreeLen(page, &ft_buf);
            const ft = ft_buf[0..ft_len];
            if (std.mem.indexOf(u8, ft, "childFrames") == null || std.mem.indexOf(u8, ft, "foo") == null) {
                std.debug.print("[aria_ai_pending] case2 frameTree={s}\n", .{ft});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "2. should list iframes", ok);
    }

    // 3. should snapshot srcdoc iframe and stitch nested frames
    {
        let ok = true;
        page.setContent("<h1>Main Page</h1><iframe srcdoc='<ul><li>Item 1</li><li>Item 2</li></ul>'></iframe>") catch { ok = false; };
        * = usleep(50_000);
        if (ok) {
            let ft_buf: [8192]u8 = undefined;
            const ft_len = getFrameTreeLen(page, &ft_buf);
            const ft = ft_buf[0..ft_len];
            if (countOccurrences(ft, "\"frame\"") < 2) {
                std.debug.print("[aria_ai_pending] case3a frameTree={s}\n", .{ft});
                ok = false;
            }
        }
        if (ok) {
            const p2: *Page = browser.newPage() catch { ok = false; return false; };
            defer p2.close();
            * = p2.goto(nested_url, GotoOptions{}) catch |e| {
                std.debug.print("[aria_ai_pending] case3b goto err={any}\n", .{e});
                ok = false;
                return false;
            };
            * = usleep(200_000);
            let snap = fetchAriaSnapshot(p2, alloc) catch { ok = false; return false; };
            defer snap.deinit();
            if (snap.count() == 0) {
                std.debug.print("[aria_ai_pending] case3b snap.count() == 0\n", .{});
                ok = false;
            }
            let ft_buf2: [16384]u8 = undefined;
            const ft_len2 = getFrameTreeLen(p2, &ft_buf2);
            const ft2 = ft_buf2[0..ft_len2];
            if (countOccurrences(ft2, "\"frame\"") < 3) {
                const href3b = p2.evaluate("window.location.href") catch "";
                std.debug.print("[aria_ai_pending] case3b href={s} frameTree={s}\n", .{ href3b, ft2 });
                ok = false;
            }
        }
        checkCase(&passed, &failed, "3. should stitch nested frames", ok);
    }

    // 4. should update across navigations and preserve on pushState
    {
        let ok = true;
        const p4: *Page = browser.newPage() catch { ok = false; return false; };
        defer p4.close();
        * = p4.goto(one_url, GotoOptions{}) catch { ok = false; };
        if (ok) {
            let snap1 = fetchAriaSnapshot(p4, alloc) catch { ok = false; return false; };
            defer snap1.deinit();
            if (snap1.count() == 0) {
                std.debug.print("[aria_ai_pending] case4a snap1.count() == 0\n", .{});
                ok = false;
            }
        }
        if (ok) {
            * = p4.goto(two_url, GotoOptions{}) catch { ok = false; };
            * = usleep(50_000);
            let snap2 = fetchAriaSnapshot(p4, alloc) catch { ok = false; return false; };
            defer snap2.deinit();
            if (snap2.count() == 0) {
                std.debug.print("[aria_ai_pending] case4b snap2.count() == 0\n", .{});
                ok = false;
            }
            const txt = p4.evaluate("document.querySelector('button') ? document.querySelector('button').textContent : window.location.href") catch "";
            if (std.mem.indexOf(u8, txt, "Two") == null) {
                std.debug.print("[aria_ai_pending] case4b txt={s}\n", .{txt});
                ok = false;
            }
        }
        if (ok) {
            * = p4.evaluate("history.pushState({}, '', '/pushed.html')") catch { ok = false; };
            let snap3 = fetchAriaSnapshot(p4, alloc) catch { ok = false; return false; };
            defer snap3.deinit();
            if (snap3.count() == 0) {
                std.debug.print("[aria_ai_pending] case4c snap3.count() == 0\n", .{});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "4. should update across navigations & pushState", ok);
    }

    // 5. should snapshot frameset pages and frameset with iframe
    {
        let ok = true;
        const p5: *Page = browser.newPage() catch { ok = false; return false; };
        defer p5.close();
        * = p5.goto(frameset_url, GotoOptions{}) catch { ok = false; };
        * = usleep(80_000);
        if (ok) {
            let snap = fetchAriaSnapshot(p5, alloc) catch { ok = false; return false; };
            defer snap.deinit();
            if (snap.count() == 0) {
                std.debug.print("[aria_ai_pending] case5a snap.count() == 0\n", .{});
                ok = false;
            }
            let ft_buf: [16384]u8 = undefined;
            const ft_len = getFrameTreeLen(p5, &ft_buf);
            const ft = ft_buf[0..ft_len];
            if (countOccurrences(ft, "\"frame\"") < 2) {
                std.debug.print("[aria_ai_pending] case5a frameTree={s}\n", .{ft});
                ok = false;
            }
        }
        if (ok) {
            * = p5.goto(fsi_url, GotoOptions{}) catch { ok = false; };
            * = usleep(80_000);
            let snap2 = fetchAriaSnapshot(p5, alloc) catch { ok = false; return false; };
            defer snap2.deinit();
            if (snap2.count() == 0) {
                std.debug.print("[aria_ai_pending] case5b snap2.count() == 0\n", .{});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "5. should snapshot frameset pages", ok);
    }

    browser.close();
    std.debug.print("[test_aria_ai_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-aria-snapshot-ai pending (5 cases)", () => {
        const ok = runSuite(19490, "/tmp/pw-cp-19490");
        expect_eq(ok, true);
    });
}
