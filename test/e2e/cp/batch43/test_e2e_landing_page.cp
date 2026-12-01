import { CdpClient, checkCase, shouldRunCase, httpGetLocal } from "./batch43_helpers";

fn containsStr(haystack: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, haystack, needle) != null;
}

fn checkExampleHref(html: []const u8, frontend: []const u8, scheme: []const u8, host: []const u8): bool {
    let buf: [1024]u8 = undefined;
    // endpoint = `${host}/devtools/page/kitesurf?initialUrl=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FKitesurfing`
    // encodeURIComponent(endpoint): '/' -> '%2F', '?' -> '%3F', '=' -> '%3D', '%' -> '%25', ':' -> '%3A'
    // Wait: let's match exact encoded substring of host + "%2Fdevtools%2Fpage%2Fkitesurf%3FinitialUrl%3Dhttps%253A%252F%252Fen.wikipedia.org%252Fwiki%252FKitesurfing"
    let host_enc_buf: [256]u8 = undefined;
    let hlen: usize = 0;
    for (c of host) {
        if (c == ':') {
            host_enc_buf[hlen] = '%';
            host_enc_buf[hlen + 1] = '3';
            host_enc_buf[hlen + 2] = 'A';
            hlen += 3;
        } else {
            host_enc_buf[hlen] = c;
            hlen += 1;
        }
    }
    const host_enc = host_enc_buf[0..hlen];
    const needle = std.fmt.bufPrint(
        &buf,
        "href=\"{s}?{s}={s}%2Fdevtools%2Fpage%2Fkitesurf%3FinitialUrl%3Dhttps%253A%252F%252Fen.wikipedia.org%252Fwiki%252FKitesurfing\"",
        .{ frontend, scheme, host_enc },
    ) catch return false;
    return containsStr(html, needle);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_landing_page] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "serves-landing-page-without-inspector-params")) {
        const paths: [3][]const u8 = [
            "/",
            "/?url=ftp%3A%2F%2Fexample.com%2F",
            "/?url=nope",
        ];
        let ok = true;
        for (p of paths) {
            if (res := httpGetLocal(alloc, port, p, "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\n")) {
                let r = res;
                defer r.deinit(alloc);
                const ct = r.getHeader("content-type") orelse "";
                const csp = r.getHeader("content-security-policy") orelse "";
                const html = r.body();
                const case_ok = r.status == 200 &&
                    r.getHeader("location") == null &&
                    std.mem.eql(u8, ct, "text/html; charset=utf-8") &&
                    containsStr(csp, "default-src 'none'") &&
                    containsStr(csp, "form-action 'self'") &&
                    containsStr(html, "<form class=\"omnibox\" action=\"/\" method=\"get\"") &&
                    checkExampleHref(html, "https://example.com/devtools", "wss", "ks.invalid") &&
                    containsStr(html, "DevTools loads from <code>example.com</code>") &&
                    containsStr(html, "wss://ks.invalid/devtools/browser") &&
                    containsStr(html, "wss://ks.invalid/devtools/page/kitesurf") &&
                    containsStr(html, "<a href=\"/json/version\">") &&
                    !containsStr(html, "chrome://inspect/#devices");
                if (!case_ok) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_landing_page", *passed, *failed, "serves-landing-page-without-inspector-params", ok);
    }

    if (shouldRunCase(case_filter, "over-http-adds-chrome-inspect-steps")) {
        let host_hdr_buf: [128]u8 = undefined;
        const host_hdr = std.fmt.bufPrint(&host_hdr_buf, "Host: 127.0.0.1:{d}\r\n", .{port}) catch "";
        let ok = false;
        if (res := httpGetLocal(alloc, port, "/", host_hdr)) {
            let r = res;
            defer r.deinit(alloc);
            const html = r.body();
            let code_buf: [64]u8 = undefined;
            const code_str = std.fmt.bufPrint(&code_buf, "<code>127.0.0.1:{d}</code>", .{port}) catch "";
            let ws_buf: [128]u8 = undefined;
            const ws_str = std.fmt.bufPrint(&ws_buf, "ws://127.0.0.1:{d}/devtools/browser", .{port}) catch "";
            ok = r.status == 200 &&
                containsStr(html, "chrome://inspect/#devices") &&
                containsStr(html, code_str) &&
                containsStr(html, ws_str);
        }
        checkCase("e2e_landing_page", *passed, *failed, "over-http-adds-chrome-inspect-steps", ok);
    }

    if (shouldRunCase(case_filter, "opened-as-localhost-examples-connect-to-127")) {
        let host_hdr_buf: [128]u8 = undefined;
        const host_hdr = std.fmt.bufPrint(&host_hdr_buf, "Host: localhost:{d}\r\n", .{port}) catch "";
        let ok = false;
        if (res := httpGetLocal(alloc, port, "/", host_hdr)) {
            let r = res;
            defer r.deinit(alloc);
            let target_host_buf: [64]u8 = undefined;
            const target_host = std.fmt.bufPrint(&target_host_buf, "127.0.0.1:{d}", .{port}) catch "";
            ok = r.status == 200 &&
                checkExampleHref(r.body(), "https://example.com/devtools", "ws", target_host);
        }
        checkCase("e2e_landing_page", *passed, *failed, "opened-as-localhost-examples-connect-to-127", ok);
    }

    if (shouldRunCase(case_filter, "same-origin-frontend-serves-same-origin-examples")) {
        let ok = false;
        if (res := httpGetLocal(alloc, port, "/", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n")) {
            let r = res;
            defer r.deinit(alloc);
            const html = r.body();
            ok = r.status == 200 &&
                containsStr(html, "<form class=\"omnibox\" action=\"/\" method=\"get\"") &&
                checkExampleHref(html, "https://ks.invalid/inspector/inspector.html", "wss", "ks.invalid") &&
                !containsStr(html, "DevTools loads from");
        }
        checkCase("e2e_landing_page", *passed, *failed, "same-origin-frontend-serves-same-origin-examples", ok);
    }

    if (shouldRunCase(case_filter, "without-frontend-leaves-only-cdp-endpoints")) {
        let ok = false;
        if (res := httpGetLocal(alloc, port, "/", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: none\r\n")) {
            let r = res;
            defer r.deinit(alloc);
            const html = r.body();
            ok = r.status == 200 &&
                !containsStr(html, "<form") &&
                containsStr(html, "serves no DevTools frontend") &&
                containsStr(html, "wss://ks.invalid/devtools/browser") &&
                containsStr(html, "wss://ks.invalid/devtools/page/kitesurf") &&
                containsStr(html, "browserWSEndpoint");
        }
        checkCase("e2e_landing_page", *passed, *failed, "without-frontend-leaves-only-cdp-endpoints", ok);
    }

    std.debug.print("[e2e_landing_page] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
