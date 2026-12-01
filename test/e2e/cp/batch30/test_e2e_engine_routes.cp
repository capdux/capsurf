import { CdpClient, checkCase, shouldRunCase, httpGet } from "./batch30_helpers";

fn checkStatus(alloc: std.mem.Allocator, port: u16, path: []const u8, headers: []const u8, expected: u16): bool {
    let resp = httpGet(alloc, port, path, headers) catch return false;
    defer resp.deinit();
    return resp.status == expected;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_engine_routes] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the engine has no built-in playground assets")) {
        const ok = checkStatus(alloc, port, "/index.html", "Host: ks.invalid\r\n", 404) &&
            checkStatus(alloc, port, "/playground.css", "Host: ks.invalid\r\n", 404) &&
            checkStatus(alloc, port, "/playground.js", "Host: ks.invalid\r\n", 404);
        checkCase("e2e_engine_routes", *passed, *failed, "the engine has no built-in playground assets", ok);
    }

    if (shouldRunCase(case_filter, "local HTTP inspection uses ws rather than wss")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?inspect=1", "Host: ks.invalid\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = (std.mem.indexOf(u8, loc, "ws=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") != null ||
                        std.mem.indexOf(u8, loc, "ws=ks.invalid/devtools/page/kitesurf") != null) &&
                        std.mem.indexOf(u8, loc, "wss=") == null;
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "local HTTP inspection uses ws rather than wss", ok);
    }

    if (shouldRunCase(case_filter, "/health answers OK")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/health", "Host: ks.invalid\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            ok = resp.status == 200 && std.mem.eql(u8, resp.body(), "kitesurf: OK\n");
        }
        checkCase("e2e_engine_routes", *passed, *failed, "/health answers OK", ok);
    }

    if (shouldRunCase(case_filter, "/json/version advertises the browser WS on the request host, with or without a trailing slash")) {
        let ok = true;
        const paths: [2][]const u8 = [ "/json/version", "/json/version/" ];
        for (p of paths) {
            if (resp_opt := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\n") catch null)) {
                let resp = resp_opt;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "\"Protocol-Version\": \"1.3\"") == null ||
                    std.mem.indexOf(u8, b, "\"webSocketDebuggerUrl\": \"wss://ks.invalid/devtools/browser\"") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_engine_routes",
            *passed,
            *failed,
            "/json/version advertises the browser WS on the request host, with or without a trailing slash",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "/json, /json/list and /json/list/ list the one synthetic page target")) {
        let ok = true;
        const paths: [3][]const u8 = [ "/json", "/json/list", "/json/list/" ];
        for (p of paths) {
            if (resp_opt := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\n") catch null)) {
                let resp = resp_opt;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "\"id\": \"kitesurf\"") == null ||
                    std.mem.indexOf(u8, b, "\"webSocketDebuggerUrl\": \"wss://ks.invalid/devtools/page/kitesurf\"") == null ||
                    std.mem.indexOf(u8, b, "\"devtoolsFrontendUrl\": \"https://example.com/devtools?wss=ks.invalid/devtools/page/kitesurf\"") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_engine_routes",
            *passed,
            *failed,
            "/json, /json/list and /json/list/ list the one synthetic page target",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "discovery without a hosted inspector advertises Chrome's bundled frontend")) {
        let ok = true;
        const paths: [3][]const u8 = [ "/json", "/json/list", "/json/list/" ];
        for (p of paths) {
            if (r_http := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Inspector-Base: none\r\n") catch null)) {
                let resp = r_http;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "ws://ks.invalid/devtools/page/kitesurf") == null ||
                    std.mem.indexOf(u8, b, "devtools://devtools/bundled/inspector.html?ws=ks.invalid/devtools/page/kitesurf") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
            if (r_https := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: none\r\n") catch null)) {
                let resp = r_https;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "wss://ks.invalid/devtools/page/kitesurf") == null ||
                    std.mem.indexOf(u8, b, "devtools://devtools/bundled/inspector.html?wss=ks.invalid/devtools/page/kitesurf") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_engine_routes",
            *passed,
            *failed,
            "discovery without a hosted inspector advertises Chrome's bundled frontend",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the web Inspect shortcut still needs a hosted frontend")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?inspect=1", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: none\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            ok = resp.status == 501 && std.mem.indexOf(u8, resp.body(), "Inspector base URL not configured") != null;
        }
        checkCase("e2e_engine_routes", *passed, *failed, "the web Inspect shortcut still needs a hosted frontend", ok);
    }

    if (shouldRunCase(case_filter, "a path-only inspector base redirects to the request origin over wss")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?inspect=1", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = std.mem.eql(
                        u8,
                        loc,
                        "https://ks.invalid/inspector/inspector.html?wss=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf",
                    );
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "a path-only inspector base redirects to the request origin over wss", ok);
    }

    if (shouldRunCase(case_filter, "a path-only inspector base redirects to the request origin over ws")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?inspect=1", "Host: ks.invalid\r\nX-Inspector-Base: /inspector/inspector.html\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = std.mem.startsWith(u8, loc, "http://ks.invalid/inspector/inspector.html?") &&
                        std.mem.indexOf(u8, loc, "ws=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") != null &&
                        std.mem.indexOf(u8, loc, "wss=") == null;
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "a path-only inspector base redirects to the request origin over ws", ok);
    }

    if (shouldRunCase(case_filter, "a path-only inspector base keeps the /?url= initialUrl")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?url=https%3A%2F%2Fexample.com%2F", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = std.mem.startsWith(u8, loc, "https://ks.invalid/inspector/inspector.html?wss=") &&
                        std.mem.indexOf(u8, loc, "initialUrl") != null &&
                        std.mem.indexOf(u8, loc, "example.com") != null;
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "a path-only inspector base keeps the /?url= initialUrl", ok);
    }

    if (shouldRunCase(case_filter, "discovery advertises a path-only inspector base as a relative frontend URL")) {
        let ok = true;
        const paths: [3][]const u8 = [ "/json", "/json/list", "/json/list/" ];
        for (p of paths) {
            if (r_http := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Inspector-Base: /inspector/inspector.html\r\n") catch null)) {
                let resp = r_http;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "ws://ks.invalid/devtools/page/kitesurf") == null ||
                    std.mem.indexOf(u8, b, "/inspector/inspector.html?ws=ks.invalid/devtools/page/kitesurf") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
            if (r_https := (httpGet(alloc, port, p, "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n") catch null)) {
                let resp = r_https;
                defer resp.deinit();
                const b = resp.body();
                if (resp.status != 200 ||
                    std.mem.indexOf(u8, b, "wss://ks.invalid/devtools/page/kitesurf") == null ||
                    std.mem.indexOf(u8, b, "/inspector/inspector.html?wss=ks.invalid/devtools/page/kitesurf") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_engine_routes",
            *passed,
            *failed,
            "discovery advertises a path-only inspector base as a relative frontend URL",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "/json/protocol is an empty object")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/json/protocol", "Host: ks.invalid\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            ok = resp.status == 200 && std.mem.eql(u8, resp.body(), "{}");
        }
        checkCase("e2e_engine_routes", *passed, *failed, "/json/protocol is an empty object", ok);
    }

    if (shouldRunCase(case_filter, "/?url= redirects to the inspector with the page WS and initialUrl")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?url=https%3A%2F%2Fexample.com%2F", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = std.mem.startsWith(u8, loc, "https://example.com/devtools?wss=") &&
                        std.mem.indexOf(u8, loc, "initialUrl") != null &&
                        std.mem.indexOf(u8, loc, "example.com") != null;
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "/?url= redirects to the inspector with the page WS and initialUrl", ok);
    }

    if (shouldRunCase(case_filter, "/?inspect=1 redirects to the inspector without an initialUrl")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/?inspect=1", "Host: ks.invalid\r\nX-Forwarded-Proto: https\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            if (resp.status == 302) {
                if (loc := resp.getHeader("location")) {
                    ok = std.mem.indexOf(u8, loc, "wss=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") != null &&
                        std.mem.indexOf(u8, loc, "initialUrl") == null;
                }
            }
        }
        checkCase("e2e_engine_routes", *passed, *failed, "/?inspect=1 redirects to the inspector without an initialUrl", ok);
    }

    if (shouldRunCase(case_filter, "non-upgrade /__fixtures/* requests reach the fixtures worker")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/__fixtures/inline-script.html", "Host: ks.invalid\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            ok = resp.status == 200 && std.mem.indexOf(u8, resp.body(), "<script") != null;
        }
        checkCase("e2e_engine_routes", *passed, *failed, "non-upgrade /__fixtures/* requests reach the fixtures worker", ok);
    }

    if (shouldRunCase(case_filter, "a static fixture key that names an Object.prototype property 404s")) {
        const ok = checkStatus(alloc, port, "/__fixtures/__proto__", "Host: ks.invalid\r\n", 404) &&
            checkStatus(alloc, port, "/__fixtures/constructor", "Host: ks.invalid\r\n", 404) &&
            checkStatus(alloc, port, "/__fixtures/toString", "Host: ks.invalid\r\n", 404);
        checkCase(
            "e2e_engine_routes",
            *passed,
            *failed,
            "a static fixture key that names an Object.prototype property 404s",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an unknown path 404s")) {
        let ok = false;
        if (resp_opt := (httpGet(alloc, port, "/no-such-route", "Host: ks.invalid\r\n") catch null)) {
            let resp = resp_opt;
            defer resp.deinit();
            ok = resp.status == 404 && std.mem.eql(u8, resp.body(), "not found");
        }
        checkCase("e2e_engine_routes", *passed, *failed, "an unknown path 404s", ok);
    }

    std.debug.print("[e2e_engine_routes] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
