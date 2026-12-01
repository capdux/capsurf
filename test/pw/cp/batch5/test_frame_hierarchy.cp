import { chromium, Browser, Page, Frame, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[frame_hierarchy] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[frame_hierarchy] FAIL: {s}\n", .{name});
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
        std.debug.print("[frame_hierarchy] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let alt_empty_buf: [128]u8 = undefined;
    const alt_empty_url = std.fmt.bufPrint(&alt_empty_buf, "http://localhost:{d}/empty.html", .{http_port}) catch return false;
    let nested_buf: [128]u8 = undefined;
    const nested_url = std.fmt.bufPrint(&nested_buf, "http://127.0.0.1:{d}/frames/nested-frames.html", .{http_port}) catch return false;
    let frameset_buf: [128]u8 = undefined;
    const frameset_url = std.fmt.bufPrint(&frameset_buf, "http://127.0.0.1:{d}/frames/frameset.html", .{http_port}) catch return false;
    let one_frame_buf: [128]u8 = undefined;
    const one_frame_url = std.fmt.bufPrint(&one_frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return false;
    let shadow_buf: [128]u8 = undefined;
    const shadow_url = std.fmt.bufPrint(&shadow_buf, "http://127.0.0.1:{d}/shadow.html", .{http_port}) catch return false;
    let asset_frame_buf: [128]u8 = undefined;
    const asset_frame_url = std.fmt.bufPrint(&asset_frame_buf, "http://127.0.0.1:{d}/assets/frame.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[frame_hierarchy] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[frame_hierarchy] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should handle nested frames
    {
        let ok = true;
        * = page.goto(nested_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "1. nested frames hierarchy", false);
            return false;
        };
        defer alloc.free(frames);
        const mf = page.mainFrame() catch {
            checkCase(&passed, &failed, "1. nested frames hierarchy", false);
            return false;
        };
        const children = mf.childFrames();
        let saw_aframe = false;
        let saw_2frames = false;
        let saw_uno = false;
        let saw_dos = false;
        for (c of children) {
            if (std.mem.eql(u8, c.name(), "aframe")) saw_aframe = true;
            if (std.mem.eql(u8, c.name(), "2frames")) {
                saw_2frames = true;
                for (gc of c.childFrames()) {
                    if (std.mem.eql(u8, gc.name(), "uno")) saw_uno = true;
                    if (std.mem.eql(u8, gc.name(), "dos")) saw_dos = true;
                }
            }
        }
        ok = ok && frames.len == 5 && saw_aframe && saw_2frames && saw_uno && saw_dos;
        checkCase(&passed, &failed, "1. nested frames hierarchy", ok);
    }

    // 2. dynamic frame attach, navigate, detach
    {
        let ok = true;
        const p2: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "2. dynamic frame attach/navigate/detach", false);
            return false;
        };
        * = p2.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && attachIframeJs(alloc, p2, "frame1", asset_frame_url);
        const f_att = p2.frames(alloc) catch {
            checkCase(&passed, &failed, "2. dynamic frame attach/navigate/detach", false);
            return false;
        };
        defer alloc.free(f_att);
        ok = ok && f_att.len == 2;
        if (f1 := p2.frameByName("frame1")) {
            ok = ok && std.mem.indexOf(u8, f1.url(), "/assets/frame.html") != null;
            * = p2.evaluate("(() => { const f = document.getElementById('frame1'); f.src = '/empty.html'; return true; })()") catch { ok = false; };
            const f_nav = p2.frames(alloc) catch {
                checkCase(&passed, &failed, "2. dynamic frame attach/navigate/detach", false);
                return false;
            };
            defer alloc.free(f_nav);
            * = p2.evaluate("document.getElementById('frame1').remove()") catch { ok = false; };
            const f_det = p2.frames(alloc) catch {
                checkCase(&passed, &failed, "2. dynamic frame attach/navigate/detach", false);
                return false;
            };
            defer alloc.free(f_det);
            ok = ok && f_nav.len == 2;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "2. dynamic frame attach/navigate/detach", ok);
    }

    // 3. anchor navigation updates url and preserves mainFrame
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const mf_before = page.mainFrame() catch {
            checkCase(&passed, &failed, "3. anchor navigation preserves mainFrame", false);
            return false;
        };
        let hash_buf: [160]u8 = undefined;
        const hash_url = std.fmt.bufPrint(&hash_buf, "{s}#foo", .{empty_url}) catch {
            checkCase(&passed, &failed, "3. anchor navigation preserves mainFrame", false);
            return false;
        };
        * = page.goto(hash_url, GotoOptions{}) catch { ok = false; };
        const mf_after = page.mainFrame() catch {
            checkCase(&passed, &failed, "3. anchor navigation preserves mainFrame", false);
            return false;
        };
        ok = ok && (mf_before == mf_after) && std.mem.indexOf(u8, page.url(), "#foo") != null;
        checkCase(&passed, &failed, "3. anchor navigation preserves mainFrame", ok);
    }

    // 4. persist mainFrame on cross-origin navigation
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const mf_before = page.mainFrame() catch {
            checkCase(&passed, &failed, "4. persist mainFrame on cross-origin navigation", false);
            return false;
        };
        * = page.goto(alt_empty_url, GotoOptions{}) catch { ok = false; };
        const mf_after = page.mainFrame() catch {
            checkCase(&passed, &failed, "4. persist mainFrame on cross-origin navigation", false);
            return false;
        };
        ok = ok && (mf_before == mf_after);
        checkCase(&passed, &failed, "4. persist mainFrame on cross-origin navigation", ok);
    }

    // 5. framesets & detach child frames on navigation
    {
        let ok = true;
        const p5: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "5. framesets & detach child frames on navigation", false);
            return false;
        };
        * = p5.goto(frameset_url, GotoOptions{}) catch { ok = false; };
        const f_fs = p5.frames(alloc) catch {
            checkCase(&passed, &failed, "5. framesets & detach child frames on navigation", false);
            return false;
        };
        defer alloc.free(f_fs);
        * = p5.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const f_empty = p5.frames(alloc) catch {
            checkCase(&passed, &failed, "5. framesets & detach child frames on navigation", false);
            return false;
        };
        defer alloc.free(f_empty);
        ok = ok && f_fs.len == 5 && f_empty.len >= 1;
        checkCase(&passed, &failed, "5. framesets & detach child frames on navigation", ok);
    }

    // 6. report frame from inside shadow DOM
    {
        let ok = true;
        const p6: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "6. frame inside shadow DOM", false);
            return false;
        };
        * = p6.goto(shadow_url, GotoOptions{}) catch { ok = false; };
        const js = std.fmt.allocPrint(
            alloc,
            "(() => {{ const f = document.createElement('iframe'); f.src = '{s}'; document.body.shadowRoot.appendChild(f); return true; }})()",
            .{empty_url},
        ) catch {
            checkCase(&passed, &failed, "6. frame inside shadow DOM", false);
            return false;
        };
        defer alloc.free(js);
        * = p6.evaluate(js) catch { ok = false; };
        const frames = p6.frames(alloc) catch {
            checkCase(&passed, &failed, "6. frame inside shadow DOM", false);
            return false;
        };
        defer alloc.free(frames);
        ok = ok && frames.len >= 2 && std.mem.indexOf(u8, frames[1].url(), "/empty.html") != null;
        checkCase(&passed, &failed, "6. frame inside shadow DOM", ok);
    }

    // 7. frame.name() & frame.parentFrame() & frame.page()
    {
        let ok = true;
        const p7: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "7. frame.name/parentFrame/page", false);
            return false;
        };
        * = p7.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const mf = p7.mainFrame() catch {
            checkCase(&passed, &failed, "7. frame.name/parentFrame/page", false);
            return false;
        };
        const frames = p7.frames(alloc) catch {
            checkCase(&passed, &failed, "7. frame.name/parentFrame/page", false);
            return false;
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            const child = frames[1];
            let parent_ok = false;
            if (p := child.parentFrame()) {
                parent_ok = (p == mf);
            }
            const main_parent_null = (mf.parentFrame() == null);
            const page_ok = (mf.page() != 0) && (child.page() == mf.page());
            const name_ok = std.mem.eql(u8, child.name(), "one");
            ok = ok && parent_ok && main_parent_null && page_ok && name_ok;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "7. frame.name/parentFrame/page", ok);
    }

    std.debug.print("[frame_hierarchy] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
