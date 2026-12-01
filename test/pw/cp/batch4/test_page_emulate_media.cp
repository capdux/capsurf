import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions, EmulateMediaOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

const _keep_resp = @sizeOf(Response);

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_emulate_media] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_emulate_media] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_emulate_media] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_emulate_media] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_emulate_media] newPage error: {any}\n", .{e});
        return false;
    };
    * = page.setContent("<div>media test</div>") catch {};

    // 1. default media screen & print
    {
        const ok = evalContains(page, "matchMedia('screen').matches", "\"value\":true") &&
            evalContains(page, "matchMedia('print').matches", "\"value\":false");
        checkCase(&passed, &failed, "1. default media screen/print", ok);
    }

    // 2. emulateMedia colorScheme dark / light
    {
        let ok = true;
        page.emulateMedia(EmulateMediaOptions{ color_scheme: "dark" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('(prefers-color-scheme: dark)').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('(prefers-color-scheme: light)').matches", "\"value\":false");
        page.emulateMedia(EmulateMediaOptions{ color_scheme: "light" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('(prefers-color-scheme: light)').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('(prefers-color-scheme: dark)').matches", "\"value\":false");
        checkCase(&passed, &failed, "2. emulateMedia colorScheme dark/light", ok);
    }

    // 3. emulateMedia media print / screen
    {
        let ok = true;
        page.emulateMedia(EmulateMediaOptions{ media: "print" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('print').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('screen').matches", "\"value\":false");
        page.emulateMedia(EmulateMediaOptions{ media: "screen" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('screen').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('print').matches", "\"value\":false");
        checkCase(&passed, &failed, "3. emulateMedia media print/screen", ok);
    }

    // 4. emulateMedia reducedMotion reduce / no-preference
    {
        let ok = true;
        page.emulateMedia(EmulateMediaOptions{ reduced_motion: "reduce" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('(prefers-reduced-motion: reduce)').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('(prefers-reduced-motion: no-preference)').matches", "\"value\":false");
        page.emulateMedia(EmulateMediaOptions{ reduced_motion: "no-preference" }) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('(prefers-reduced-motion: no-preference)').matches", "\"value\":true");
        checkCase(&passed, &failed, "4. emulateMedia reducedMotion", ok);
    }

    // 5. emulateMedia updates CSS @media (prefers-color-scheme)
    {
        * = page.setContent("<style>@media (prefers-color-scheme: dark) { div { background-color: rgb(0, 0, 0); } } @media (prefers-color-scheme: light) { div { background-color: rgb(255, 255, 255); } }</style><div>Hello</div>") catch {};
        let ok = true;
        page.emulateMedia(EmulateMediaOptions{ color_scheme: "dark" }) catch { ok = false; };
        ok = ok && evalContains(page, "getComputedStyle(document.querySelector('div')).backgroundColor", "rgb(0, 0, 0)");
        page.emulateMedia(EmulateMediaOptions{ color_scheme: "light" }) catch { ok = false; };
        ok = ok && evalContains(page, "getComputedStyle(document.querySelector('div')).backgroundColor", "rgb(255, 255, 255)");
        checkCase(&passed, &failed, "5. emulateMedia updates CSS @media prefers-color-scheme", ok);
    }

    // 6. emulateMedia persists after navigation
    {
        let ok = true;
        page.emulateMedia(EmulateMediaOptions{ color_scheme: "dark", reduced_motion: "reduce" }) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && evalContains(page, "matchMedia('(prefers-color-scheme: dark)').matches", "\"value\":true");
        ok = ok && evalContains(page, "matchMedia('(prefers-reduced-motion: reduce)').matches", "\"value\":true");
        checkCase(&passed, &failed, "6. emulateMedia persists across navigation", ok);
    }

    std.debug.print("[page_emulate_media] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
