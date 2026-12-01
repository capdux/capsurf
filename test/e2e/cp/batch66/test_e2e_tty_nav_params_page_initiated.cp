import { CdpClient, checkCase, shouldRunCase } from "./batch66_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tty_nav_params_page_initiated] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const target = "https://ks.invalid/__fixtures/events.html?ks_color_scheme=dark";

    if (shouldRunCase(case_filter, "page-initiated-navigation-cannot-set-tty-flags")) {
        let ok = client.setContent(
            "<a id=l href=\"https://ks.invalid/__fixtures/events.html?ks_color_scheme=dark\" style=\"font-size:40px\">go</a>",
        );

        // 1. Click link -> page-initiated navigation
        if (ok) {
            ok = client.clickSelector("#l");
        }
        if (ok) {
            ok = client.waitForEvalTrue("location.pathname === '/__fixtures/events.html'", 10000);
        }
        if (ok) {
            ok = client.evalTrue(
                "matchMedia('(prefers-color-scheme: dark)').matches === false && location.search === '?ks_color_scheme=dark'",
            );
        }

        // 2. location.href = TARGET -> page-initiated navigation
        if (ok) {
            ok = client.setContent("<p>x</p>");
        }
        if (ok) {
            const nav_res = client.evaluate("location.href = '" ++ target ++ "'") catch "";
            if (nav_res.len > 0) alloc.free(nav_res);
            ok = client.waitForEvalTrue("location.pathname === '/__fixtures/events.html'", 15000);
        }
        if (ok) {
            ok = client.evalTrue(
                "matchMedia('(prefers-color-scheme: dark)').matches === false && location.search === '?ks_color_scheme=dark'",
            );
        }

        // 3. New page does not inherit dark color scheme
        if (ok) {
            if (other_sid := client.newPageSession()) {
                defer alloc.free(other_sid);
                const other_set = client.gotoDataHtmlWithSession(other_sid, "<p>x</p>");
                ok = other_set && client.evalTrueWithSession(
                    other_sid,
                    "matchMedia('(prefers-color-scheme: dark)').matches === false",
                );
            } else {
                ok = false;
            }
        }

        // 4. Browser-initiated Page.navigate sets tty flags and strips ks_color_scheme query param
        if (ok) {
            ok = client.gotoDomContentLoaded(target, 15000);
        }
        if (ok) {
            ok = client.evalTrue(
                "matchMedia('(prefers-color-scheme: dark)').matches === true && location.search === ''",
            );
        }

        checkCase(
            "e2e_tty_nav_params_page_initiated",
            *passed,
            *failed,
            "page-initiated-navigation-cannot-set-tty-flags",
            ok,
        );
    }

    std.debug.print("[e2e_tty_nav_params_page_initiated] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
