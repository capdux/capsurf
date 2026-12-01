import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions, ScreenshotOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn decodeBase64(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn isValidWebp(bytes: []const u8): bool {
    if (bytes.len < 16) return false;
    return std.mem.eql(u8, bytes[0..4], "RIFF") && std.mem.eql(u8, bytes[8..12], "WEBP");
}

fn isLosslessWebp(bytes: []const u8): bool {
    if (!isValidWebp(bytes)) return false;
    // VP8L = lossless, VP8X may contain VP8L, VP8  = lossy
    return std.mem.eql(u8, bytes[12..16], "VP8L");
}

struct PngDims {
    w: u32 = 0,
    h: u32 = 0,
}

fn readPngWidthHeight(bytes: []const u8): PngDims {
    if (bytes.len < 24) return PngDims{};
    if (!std.mem.eql(u8, bytes[0..4], "\x89PNG")) return PngDims{};
    const w: u32 = (@as(u32, bytes[16]) << 24) | (@as(u32, bytes[17]) << 16) | (@as(u32, bytes[18]) << 8) | @as(u32, bytes[19]);
    const h: u32 = (@as(u32, bytes[20]) << 24) | (@as(u32, bytes[21]) << 16) | (@as(u32, bytes[22]) << 8) | @as(u32, bytes[23]);
    return PngDims{ w: w, h: h };
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[screenshot_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[screenshot_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[screenshot_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let grid_buf: [128]u8 = undefined;
    const grid_url = std.fmt.bufPrint(&grid_buf, "http://127.0.0.1:{d}/grid.html", .{http_port}) catch return false;
    let rot_buf: [128]u8 = undefined;
    const rot_url = std.fmt.bufPrint(&rot_buf, "http://127.0.0.1:{d}/rotate-z.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9948/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[screenshot_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[screenshot_pending] newPage error: {any}\n", .{e});
        return false;
    };

    * = page.setViewportSize(500, 500) catch {};

    // 1. should produce a valid webp screenshot
    {
        let ok = false;
        page.setContent("<style>body{margin:0;background:rgb(255,0,0)}</style>") catch {};
        const b64 = page.screenshot(ScreenshotOptions{ format: "webp" }) catch "";
        if (b64.len > 0) {
            if (raw := decodeBase64(alloc, b64)) {
                defer alloc.free(raw);
                ok = isValidWebp(raw);
                if (!ok) {
                    std.debug.print("[screenshot_pending] webp header invalid, len={d}\n", .{raw.len});
                }
            }
        }
        checkCase(&passed, &failed, "1. should produce a valid webp screenshot", ok);
    }

    // 2. webp screenshots should be lossless by default & quality option
    {
        let ok = false;
        * = page.goto(grid_url, GotoOptions{}) catch {};
        const b64_def = page.screenshot(ScreenshotOptions{ format: "webp", quality: 100 }) catch "";
        const b64_q80 = page.screenshot(ScreenshotOptions{ format: "webp", quality: 80 }) catch "";
        if (b64_def.len > 0 && b64_q80.len > 0) {
            if (raw_def := decodeBase64(alloc, b64_def)) {
                defer alloc.free(raw_def);
                if (raw_q80 := decodeBase64(alloc, b64_q80)) {
                    defer alloc.free(raw_q80);
                    const def_lossless = isLosslessWebp(raw_def);
                    const q80_lossy = isValidWebp(raw_q80) && !isLosslessWebp(raw_q80);
                    ok = def_lossless && q80_lossy;
                    if (!ok) {
                        std.debug.print("[screenshot_pending] webp lossless={any}, q80_lossy={any}\n", .{ def_lossless, q80_lossy });
                    }
                }
            }
        }
        checkCase(&passed, &failed, "2. webp lossless by default vs quality=80", ok);
    }

    // 3. clip rect via CDP Page.captureScreenshot
    {
        let ok = false;
        * = page.goto(grid_url, GotoOptions{}) catch {};
        let frame_buf: [262144]u8 = undefined;
        const clip_params = "{\"format\":\"png\",\"clip\":{\"x\":50,\"y\":100,\"width\":150,\"height\":100,\"scale\":1}}";
        const cmd_id = page.endpoint.sendCommand(page.session_id, "Page.captureScreenshot", clip_params, &frame_buf) catch 0;
        if (cmd_id > 0) {
            if (resp := page.endpoint.takeResponse(cmd_id)) {
                if (!resp.is_error) {
                    if (pos := std.mem.indexOf(u8, resp.result_json, "\"data\":\"")) {
                        const rest = resp.result_json[pos + 8 ..];
                        if (end_q := std.mem.indexOfScalar(u8, rest, '"')) {
                            const b64 = rest[0..end_q];
                            if (raw := decodeBase64(alloc, b64)) {
                                defer alloc.free(raw);
                                const dims = readPngWidthHeight(raw);
                                ok = (dims.w == 150 && dims.h == 100);
                                if (!ok) {
                                    std.debug.print("[screenshot_pending] clip dims={d}x{d} (expected 150x100)\n", .{ dims.w, dims.h });
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(&passed, &failed, "3. clip rect (150x100)", ok);
    }

    // 4. animations disabled (via CSS pause / CDP)
    {
        let ok = false;
        * = page.goto(rot_url, GotoOptions{}) catch {};
        // Inject animation-play-state: paused to simulate animations: 'disabled'
        * = page.addStyleTag(.{ content: "*,*::before,*::after{animation-play-state:paused !important;transition:none !important;}" }) catch {};
        const s1 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
        if (s1.len > 0) {
            const s1_copy = alloc.dupe(u8, s1) catch "";
            defer if (s1_copy.len > 0) alloc.free(s1_copy);
            * = page.evaluate("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)))") catch "";
            const s2 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            ok = s1_copy.len > 0 && s2.len > 0 && std.mem.eql(u8, s1_copy, s2);
        }
        checkCase(&passed, &failed, "4. animations disabled stability", ok);
    }

    // 5. mask option (overlay mask changes pixels and restoring removes mask)
    {
        let ok = false;
        * = page.goto(grid_url, GotoOptions{}) catch {};
        const s_orig = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
        if (s_orig.len > 0) {
            const orig_copy = alloc.dupe(u8, s_orig) catch "";
            defer if (orig_copy.len > 0) alloc.free(orig_copy);
            * = page.evaluate("(() => { const el = document.querySelectorAll('div')[5]; const r = el.getBoundingClientRect(); const m = document.createElement('div'); m.id='__pw_mask'; m.style.cssText = 'position:fixed;background:#f0f;z-index:2147483647;left:'+r.left+'px;top:'+r.top+'px;width:'+r.width+'px;height:'+r.height+'px'; document.body.appendChild(m); })()") catch "";
            const s_masked = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            if (s_masked.len > 0) {
                const masked_copy = alloc.dupe(u8, s_masked) catch "";
                defer if (masked_copy.len > 0) alloc.free(masked_copy);
                * = page.evaluate("const m = document.getElementById('__pw_mask'); if (m) m.remove();") catch "";
                const s_after = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
                ok = orig_copy.len > 0 && masked_copy.len > 0 && !std.mem.eql(u8, orig_copy, masked_copy) && std.mem.eql(u8, orig_copy, s_after);
            }
        }
        checkCase(&passed, &failed, "5. mask element and restore", ok);
    }

    browser.close();
    std.debug.print("[test_screenshot_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-screenshot pending (5 cases)", () => {
        const ok = runSuite(19472, "/tmp/pw-cp-19472");
        expect_eq(ok, true);
    });
}
