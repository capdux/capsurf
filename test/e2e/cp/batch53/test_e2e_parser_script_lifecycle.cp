import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch53_helpers";

const ORIGIN: []const u8 = "https://ks.invalid";

const RECORDER: []const u8 =
    "<script>" ++
    "window.__ev = [];" ++
    "var isScript = function (e) { return e.target && e.target.tagName === \"SCRIPT\"; };" ++
    "document.addEventListener(\"load\", function (e) {" ++
    "  if (isScript(e)) __ev.push(\"capture:\" + e.target.id + \":\" + e.eventPhase + \":\" + e.bubbles + \":\" + e.cancelable);" ++
    "}, true);" ++
    "document.addEventListener(\"load\", function (e) { if (isScript(e)) __ev.push(\"bubble:\" + e.target.id); });" ++
    "document.addEventListener(\"error\", function (e) { if (isScript(e)) __ev.push(\"error:\" + e.target.id); }, true);" ++
    "document.addEventListener(\"DOMContentLoaded\", function () { __ev.push(\"dcl\"); });" ++
    "window.addEventListener(\"load\", function () { __ev.push(\"window-load:\" + !!window.__done); });" ++
    "</script>";

fn docUrl(alloc: std.mem.Allocator, body: []const u8): ([]u8)? {
    let u: std.ArrayList(u8) = .empty;
    errdefer u.deinit(alloc);
    u.appendSlice(alloc, ORIGIN) catch return null;
    u.appendSlice(alloc, "/__fixtures/policy-doc.html?body=") catch return null;
    appendUrlEncoded(alloc, *u, body) catch return null;
    return u.toOwnedSlice(alloc) catch return null;
}

fn sriForTag(alloc: std.mem.Allocator, tag: []const u8): ([]u8)? {
    let src: std.ArrayList(u8) = .empty;
    defer src.deinit(alloc);
    src.appendSlice(alloc, "globalThis.__ksRan = (globalThis.__ksRan || []).concat([\"") catch return null;
    src.appendSlice(alloc, tag) catch return null;
    src.appendSlice(alloc, "\"]);\n") catch return null;

    let digest: [48]u8 = undefined;
    std.crypto.hash.sha2.Sha384.hash(src.items, &digest, .{});

    const prefix = "sha384-";
    const enc_len = std.base64.standard.Encoder.calcSize(digest.len);
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return null;
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], &digest);
    return out;
}

fn gotoDocAndWaitEvents(alloc: std.mem.Allocator, client: *CdpClient, body: []const u8): bool {
    const url = docUrl(alloc, body) orelse return false;
    defer alloc.free(url);
    if (!client.navigate(url)) return false;
    return client.waitForTrue(
        "((globalThis.__ev || []).some((e) => e.startsWith('window-load')))",
        20000,
    );
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_parser_script_lifecycle] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: regular and defer scripts fire load after their body, before DOMContentLoaded
    if (shouldRunCase(case_filter, "regular and defer scripts fire load after their body, before DOMContentLoaded")) {
        const body =
            RECORDER ++
            "<script id=\"r\" src=\"https://ks.invalid/__fixtures/policy-script.js?tag=r\" onload=\"__ev.push('onload:r:' + __ksRan.join())\"></script>" ++
            "<script id=\"i\">__ev.push(\"inline\");</script>" ++
            "<script id=\"d\" defer src=\"https://ks.invalid/__fixtures/policy-script.js?tag=d\" onload=\"__ev.push('onload:d:' + __ksRan.join())\"></script>";
        const loaded = gotoDocAndWaitEvents(alloc, *client, body);
        const ok = loaded && client.evalTrue(
            "JSON.stringify(globalThis.__ev || []) === JSON.stringify([" ++
            "  'capture:r:1:false:false'," ++
            "  'onload:r:r'," ++
            "  'inline'," ++
            "  'capture:d:1:false:false'," ++
            "  'onload:d:r,d'," ++
            "  'dcl'," ++
            "  'window-load:false'" ++
            "])",
        );
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "regular and defer scripts fire load after their body, before DOMContentLoaded",
            ok,
        );
    }

    // Case 2: an async script's onload runs before window load
    if (shouldRunCase(case_filter, "an async script's onload runs before window load")) {
        const body =
            RECORDER ++
            "<script id=\"a\" async src=\"https://ks.invalid/__fixtures/policy-script.js?tag=a\" onload=\"window.__done = true\"></script>";
        const loaded = gotoDocAndWaitEvents(alloc, *client, body);
        const ok = loaded && client.evalTrue(
            "JSON.stringify(globalThis.__ev || []) === JSON.stringify(['dcl', 'capture:a:1:false:false', 'window-load:true'])",
        );
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "an async script's onload runs before window load",
            ok,
        );
    }

    // Case 3: a DOMContentLoaded loader that waits on an async script's load proceeds
    if (shouldRunCase(case_filter, "a DOMContentLoaded loader that waits on an async script's load proceeds")) {
        let ok = false;
        if (integrity := sriForTag(alloc, "ot")) {
            defer alloc.free(integrity);
            let body_buf: std.ArrayList(u8) = .empty;
            defer body_buf.deinit(alloc);
            const build_ok = blk: {
                body_buf.appendSlice(alloc, "<script id=\"ot\" async src=\"https://ks.invalid/__fixtures/policy-script.js?tag=ot\" integrity=\"") catch break :blk false;
                body_buf.appendSlice(alloc, integrity) catch break :blk false;
                body_buf.appendSlice(alloc, "\" crossorigin=\"anonymous\" onload=\"window.__otDone = true\" onerror=\"window.__otDone = true\"></script>") catch break :blk false;
                body_buf.appendSlice(alloc,
                    "<script>" ++
                    "document.addEventListener(\"DOMContentLoaded\", function () {" ++
                    "  var e = document.getElementById(\"ot\");" ++
                    "  var go = function () {" ++
                    "    setTimeout(function () {" ++
                    "      var s = document.createElement(\"script\");" ++
                    "      s.src = \"https://ks.invalid/__fixtures/policy-script.js?tag=tools\";" ++
                    "      document.head.appendChild(s);" ++
                    "    }, 0);" ++
                    "  };" ++
                    "  if (!e || window.__otDone) return go();" ++
                    "  e.addEventListener(\"load\", go, { once: true });" ++
                    "  e.addEventListener(\"error\", go, { once: true });" ++
                    "});" ++
                    "</script>",
                ) catch break :blk false;
                break :blk true;
            };
            if (build_ok) {
                if (url := docUrl(alloc, body_buf.items)) {
                    defer alloc.free(url);
                    if (client.navigate(url)) {
                        const waited = client.waitForTrue(
                            "((globalThis.__ksRan || []).includes('tools'))",
                            20000,
                        );
                        ok = waited && client.evalTrue(
                            "JSON.stringify({ ran: globalThis.__ksRan, done: globalThis.__otDone }) === JSON.stringify({ ran: ['ot', 'tools'], done: true })",
                        );
                    }
                }
            }
        }
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "a DOMContentLoaded loader that waits on an async script's load proceeds",
            ok,
        );
    }

    // Case 4: an SRI mismatch fires error, not load, and the body does not run
    if (shouldRunCase(case_filter, "an SRI mismatch fires error, not load, and the body does not run")) {
        let ok = false;
        if (integrity := sriForTag(alloc, "bad")) {
            defer alloc.free(integrity);
            let body_buf: std.ArrayList(u8) = .empty;
            defer body_buf.deinit(alloc);
            const build_ok = blk: {
                body_buf.appendSlice(alloc, RECORDER) catch break :blk false;
                body_buf.appendSlice(alloc, "<script id=\"bad\" src=\"https://ks.invalid/__fixtures/policy-script.js?tag=bad&extra=1\" integrity=\"") catch break :blk false;
                body_buf.appendSlice(alloc, integrity) catch break :blk false;
                body_buf.appendSlice(alloc, "\" crossorigin=\"anonymous\" onload=\"__ev.push('onload:bad')\" onerror=\"__ev.push('onerror:bad')\"></script>") catch break :blk false;
                break :blk true;
            };
            if (build_ok) {
                const loaded = gotoDocAndWaitEvents(alloc, *client, body_buf.items);
                ok = loaded && client.evalTrue(
                    "JSON.stringify(globalThis.__ev || []) === JSON.stringify(['error:bad', 'onerror:bad', 'dcl', 'window-load:false']) && globalThis.__ksRan === undefined",
                );
            }
        }
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "an SRI mismatch fires error, not load, and the body does not run",
            ok,
        );
    }

    // Case 5: a failed fetch fires error in document order
    if (shouldRunCase(case_filter, "a failed fetch fires error in document order")) {
        const body =
            RECORDER ++
            "<script id=\"gone\" src=\"https://ks.invalid/__fixtures/no-such-script.js\" onerror=\"__ev.push('onerror:gone')\"></script>" ++
            "<script id=\"i\">__ev.push(\"inline\");</script>";
        const loaded = gotoDocAndWaitEvents(alloc, *client, body);
        const ok = loaded && client.evalTrue(
            "JSON.stringify(globalThis.__ev || []) === JSON.stringify(['error:gone', 'onerror:gone', 'inline', 'dcl', 'window-load:false'])",
        );
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "a failed fetch fires error in document order",
            ok,
        );
    }

    // Case 6: duplicate script URLs keep their own lifecycle targets
    if (shouldRunCase(case_filter, "duplicate script URLs keep their own lifecycle targets")) {
        const body =
            RECORDER ++
            "<script src=\"https://ks.invalid/__fixtures/policy-script.js?tag=dup\" onload=\"__ev.push('onload:a'); this.parentNode.insertBefore(document.createElement('script'), this)\"></script>" ++
            "<script src=\"https://ks.invalid/__fixtures/policy-script.js?tag=dup\" onload=\"__ev.push('onload:b')\"></script>";
        const loaded = gotoDocAndWaitEvents(alloc, *client, body);
        const ok = loaded && client.evalTrue(
            "JSON.stringify((globalThis.__ev || []).filter((e) => e.startsWith('onload:'))) === JSON.stringify(['onload:a', 'onload:b'])",
        );
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "duplicate script URLs keep their own lifecycle targets",
            ok,
        );
    }

    // Case 7: a script inside a template does not shift lifecycle targets
    if (shouldRunCase(case_filter, "a script inside a template does not shift lifecycle targets")) {
        const body =
            RECORDER ++
            "<template><script src=\"https://ks.invalid/__fixtures/policy-script.js?tag=inert\"></script></template>" ++
            "<script id=\"a\" src=\"https://ks.invalid/__fixtures/policy-script.js?tag=tpl\" onload=\"__ev.push('onload:a')\"></script>" ++
            "<script id=\"b\" src=\"https://ks.invalid/__fixtures/policy-script.js?tag=tpl\" onload=\"__ev.push('onload:b')\"></script>";
        const loaded = gotoDocAndWaitEvents(alloc, *client, body);
        const ok = loaded && client.evalTrue(
            "JSON.stringify((globalThis.__ev || []).filter((e) => e.startsWith('onload:'))) === JSON.stringify(['onload:a', 'onload:b'])",
        );
        checkCase(
            "e2e_parser_script_lifecycle",
            *passed,
            *failed,
            "a script inside a template does not shift lifecycle targets",
            ok,
        );
    }

    std.debug.print("[e2e_parser_script_lifecycle] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
