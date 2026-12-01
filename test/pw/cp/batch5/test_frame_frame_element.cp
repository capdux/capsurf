import { chromium, Browser, Page, Frame, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[frame_frame_element] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[frame_frame_element] FAIL: {s}\n", .{name});
    }
}

fn attachIframeJs(alloc: std.mem.Allocator, page: *Page, id: []const u8, url: []const u8): bool {
    const js = std.fmt.allocPrint(
        alloc,
        "(() => {{ const f = document.createElement('iframe'); f.id = '{s}'; f.name = '{s}'; f.src = '{s}'; document.body.appendChild(f); return f.id; }})()",
        .{ id, id, url },
    ) catch return false;
    defer alloc.free(js);
    const res = page.evaluate(js) catch return false;
    return std.mem.indexOf(u8, res, id) != null;
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[frame_frame_element] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let frameset_buf: [128]u8 = undefined;
    const frameset_url = std.fmt.bufPrint(&frameset_buf, "http://127.0.0.1:{d}/frames/frameset.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[frame_frame_element] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[frame_frame_element] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. frame.frameElement() returns DOM.getFrameOwner backendNodeId for attached frames
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachIframeJs(alloc, page, "frame1", empty_url);
        ok = ok && attachIframeJs(alloc, page, "frame2", empty_url);
        ok = ok && attachIframeJs(alloc, page, "frame3", empty_url);

        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "1. frame.frameElement() for attached frames", false);
            return false;
        };
        defer alloc.free(frames);

        const f1_opt = page.frameByName("frame1");
        const f3_opt = page.frameByName("frame3");
        if (f1 := f1_opt) {
            if (f3 := f3_opt) {
                const owner1 = f1.frameElement() catch "";
                const owner3 = f3.frameElement() catch "";
                ok = ok && frames.len >= 4 &&
                    std.mem.indexOf(u8, owner1, "backendNodeId") != null &&
                    std.mem.indexOf(u8, owner3, "backendNodeId") != null &&
                    !std.mem.eql(u8, owner1, owner3);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "1. frame.frameElement() for attached frames", ok);
    }

    // 2. frame.frameElement() round-trip via frameByName and frameByUrl
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachIframeJs(alloc, page, "frame1", empty_url);
        if (f1 := page.frameByName("frame1")) {
            const owner = f1.frameElement() catch "";
            ok = ok && std.mem.indexOf(u8, owner, "backendNodeId") != null &&
                std.mem.eql(u8, f1.name(), "frame1");
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "2. frameElement() with frameByName lookup", ok);
    }

    // 3. frame.frameElement() works with frameset
    {
        let ok = true;
        * = page.goto(frameset_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "3. frameElement() works with frameset", false);
            return false;
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            const owner = frames[1].frameElement() catch "";
            ok = ok && std.mem.indexOf(u8, owner, "backendNodeId") != null;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "3. frameElement() works with frameset", ok);
    }

    // 4. frame.frameElement() fails/errors when frame is detached
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachIframeJs(alloc, page, "frame1", empty_url);
        if (f1 := page.frameByName("frame1")) {
            * = page.evaluate("document.getElementById('frame1').remove()") catch { ok = false; };
            const frames_after = page.frames(alloc) catch {
                checkCase(&passed, &failed, "4. frameElement() errors when detached", false);
                return false;
            };
            defer alloc.free(frames_after);
            // Verify frame is no longer in page.frames or frameElement() errors if detached
            let still_present = false;
            for (fr of frames_after) {
                if (std.mem.eql(u8, fr.name(), "frame1")) still_present = true;
            }
            if (f1.isDetached()) {
                let threw = false;
                * = f1.frameElement() catch { threw = true; };
                ok = ok && threw;
            } else {
                ok = ok && !still_present;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "4. frameElement() errors or removes when detached", ok);
    }

    // 5. frameElement() inside closed shadow root
    {
        let ok = true;
        const p5: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "5. frameElement() inside closed shadow root", false);
            return false;
        };
        * = p5.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = p5.setContent(
            "<div id=\"framecontainer\"></div>" ++
            "<script>" ++
            "const iframe = document.createElement('iframe');" ++
            "iframe.setAttribute('name', 'myframe');" ++
            "iframe.setAttribute('srcdoc', 'find me');" ++
            "const div = document.getElementById('framecontainer');" ++
            "const host = div.attachShadow({ mode: 'closed' });" ++
            "host.appendChild(iframe);" ++
            "</script>",
        ) catch { ok = false; };
        const frames = p5.frames(alloc) catch {
            checkCase(&passed, &failed, "5. frameElement() inside closed shadow root", false);
            return false;
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            const owner = frames[1].frameElement() catch "";
            ok = ok && std.mem.indexOf(u8, owner, "backendNodeId") != null &&
                std.mem.eql(u8, frames[1].name(), "myframe");
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "5. frameElement() inside closed shadow root", ok);
    }

    // 6. frameElement() inside declarative shadow root
    {
        let ok = true;
        const p6: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "6. frameElement() inside declarative shadow root", false);
            return false;
        };
        * = p6.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = p6.setContent(
            "<div>" ++
            "<template shadowrootmode=\"open\">" ++
            "<iframe name=\"myframe\" srcdoc=\"<h1>Hi!</h1>\"></iframe>" ++
            "<slot></slot>" ++
            "</template>" ++
            "<span>footer</span>" ++
            "</div>",
        ) catch { ok = false; };
        const frames = p6.frames(alloc) catch {
            checkCase(&passed, &failed, "6. frameElement() inside declarative shadow root", false);
            return false;
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            const owner = frames[1].frameElement() catch "";
            ok = ok && std.mem.indexOf(u8, owner, "backendNodeId") != null &&
                std.mem.eql(u8, frames[1].name(), "myframe");
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "6. frameElement() inside declarative shadow root", ok);
    }

    std.debug.print("[frame_frame_element] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
