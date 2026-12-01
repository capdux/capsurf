import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch62_helpers";

const SCRIPTS: []const u8 =
    "<script>window.r = {}; var shared = 41;</script>" ++
    "<script>window.r.shared = shared + 1; window.r.awaitInString = \"please await\";</script>" ++
    "<script type=\"module\">const s = `\n" ++
    "import x from \"./missing-from-template.js\";\n" ++
    "`; window.r.importInTemplate = 1;</script>" ++
    "<script type=\"module\">// import y from \"./missing-from-comment.js\";\n" ++
    "window.r.importInComment = 1;</script>" ++
    "<script type=\"module\">export default function f() { return 3; }\n" ++
    "window.r.exportDefault = f();</script>" ++
    "<script type=\"module\">await Promise.resolve(); window.r.topLevelAwait = 1;</script>" ++
    "<script type=\"module\">try { undeclared = 1; window.r.strict = false; } catch (e) { window.r.strict = e instanceof ReferenceError; }\n" ++
    "window.r.thisUndefined = this === undefined; window.r.metaUrl = typeof import.meta.url;</script>";

const EXPECTED_JSON: []const u8 =
    "{\"shared\":42,\"awaitInString\":\"please await\",\"importInTemplate\":1,\"importInComment\":1,\"exportDefault\":3,\"topLevelAwait\":1,\"strict\":true,\"thisUndefined\":true,\"metaUrl\":\"string\"}";

const EXPECTED_WITH_LIVE_JSON: []const u8 =
    "{\"shared\":42,\"awaitInString\":\"please await\",\"importInTemplate\":1,\"importInComment\":1,\"exportDefault\":3,\"topLevelAwait\":1,\"strict\":true,\"thisUndefined\":true,\"metaUrl\":\"string\",\"liveBinding\":1}";

fn runTemplateCase(client: *CdpClient, alloc: std.mem.Allocator, has_sibling: bool): bool {
    if (!client.resetTarget()) return false;
    if (!client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30000)) return false;

    const setup_ok = client.evalTrue(
        "(() => {" ++
        "  window.__msgs = [];" ++
        "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
        "  return true;" ++
        "})()",
    );
    if (!setup_ok) return false;

    let body: std.ArrayList(u8) = .empty;
    defer body.deinit(alloc);
    body.appendSlice(alloc, "<template><script>parent.postMessage(\"template\", \"*\")</script></template>") catch return false;
    if (has_sibling) {
        body.appendSlice(alloc, "<script src=\"https://ks-other.invalid/__fixtures/oopif-csp-hop/batch62tpl.js\"></script>") catch return false;
    }
    body.appendSlice(alloc, "<script>addEventListener(\"load\", () => parent.postMessage(\"loaded\", \"*\"))</script>") catch return false;

    let url_buf: std.ArrayList(u8) = .empty;
    defer url_buf.deinit(alloc);
    url_buf.appendSlice(alloc, "https://ks-other.invalid/__fixtures/policy-doc.html?body=") catch return false;
    appendUrlEncoded(alloc, *url_buf, body.items) catch return false;

    let inject_buf: std.ArrayList(u8) = .empty;
    defer inject_buf.deinit(alloc);
    inject_buf.appendSlice(alloc, "(() => { const f = document.createElement('iframe'); f.src = '") catch return false;
    inject_buf.appendSlice(alloc, url_buf.items) catch return false;
    inject_buf.appendSlice(alloc, "'; document.body.appendChild(f); return true; })()") catch return false;

    if (!client.evalTrue(inject_buf.items)) return false;
    if (!client.waitForTrue("(window.__msgs || []).includes('loaded')", 20000)) return false;

    if (has_sibling) {
        return client.evalTrue("JSON.stringify(window.__msgs) === JSON.stringify(['ran:batch62tpl', 'loaded'])");
    }
    return client.evalTrue("JSON.stringify(window.__msgs) === JSON.stringify(['loaded'])");
}

fn runModuleCase(client: *CdpClient, alloc: std.mem.Allocator, csp: []const u8, body: []const u8, expected_json: []const u8): bool {
    if (!client.resetTarget()) return false;
    if (!client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30000)) return false;

    const setup_ok = client.evalTrue(
        "(() => {" ++
        "  window.__msgs = [];" ++
        "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
        "  return true;" ++
        "})()",
    );
    if (!setup_ok) return false;

    let full_body: std.ArrayList(u8) = .empty;
    defer full_body.deinit(alloc);
    full_body.appendSlice(alloc, body) catch return false;
    full_body.appendSlice(alloc, "<script type=\"module\" nonce=\"ok\">parent.postMessage(\"done\", \"*\")</script>") catch return false;

    let url_buf: std.ArrayList(u8) = .empty;
    defer url_buf.deinit(alloc);
    url_buf.appendSlice(alloc, "https://ks-other.invalid/__fixtures/policy-doc.html?csp=") catch return false;
    appendUrlEncoded(alloc, *url_buf, csp) catch return false;
    url_buf.appendSlice(alloc, "&body=") catch return false;
    appendUrlEncoded(alloc, *url_buf, full_body.items) catch return false;

    let inject_buf: std.ArrayList(u8) = .empty;
    defer inject_buf.deinit(alloc);
    inject_buf.appendSlice(alloc, "(() => { const f = document.createElement('iframe'); f.src = '") catch return false;
    inject_buf.appendSlice(alloc, url_buf.items) catch return false;
    inject_buf.appendSlice(alloc, "'; document.body.appendChild(f); return true; })()") catch return false;

    if (!client.evalTrue(inject_buf.items)) return false;
    if (!client.waitForTrue("(window.__msgs || []).includes('done')", 20000)) return false;

    let check_buf: std.ArrayList(u8) = .empty;
    defer check_buf.deinit(alloc);
    check_buf.appendSlice(alloc, "JSON.stringify(window.__msgs) === JSON.stringify(") catch return false;
    check_buf.appendSlice(alloc, expected_json) catch return false;
    check_buf.appendSlice(alloc, ")") catch return false;
    return client.evalTrue(check_buf.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_source_script_pipeline] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // 1
    const c1 = "an OOPIF child runs classic and module scripts on boa";
    if (shouldRunCase(case_filter, c1)) {
        let ok = false;
        let dep_buf: std.ArrayList(u8) = .empty;
        defer dep_buf.deinit(alloc);
        let built = true;
        dep_buf.appendSlice(alloc, "data:text/javascript,") catch { built = false; };
        if (built) {
            appendUrlEncoded(alloc, *dep_buf, "export let n = 0; export function inc() { n++; }") catch { built = false; };
        }

        let child_buf: std.ArrayList(u8) = .empty;
        defer child_buf.deinit(alloc);
        if (built) {
            child_buf.appendSlice(alloc, "<!doctype html><body>") catch { built = false; };
            child_buf.appendSlice(alloc, SCRIPTS) catch { built = false; };
            child_buf.appendSlice(alloc, "<script type=\"module\">import { n, inc } from \"") catch { built = false; };
            child_buf.appendSlice(alloc, dep_buf.items) catch { built = false; };
            child_buf.appendSlice(alloc, "\"; inc(); window.r.liveBinding = n;</script>") catch { built = false; };
            child_buf.appendSlice(alloc, "<script>addEventListener(\"load\", () => parent.postMessage(JSON.stringify(window.r), \"*\"));</script></body>") catch { built = false; };
        }

        let parent_buf: std.ArrayList(u8) = .empty;
        defer parent_buf.deinit(alloc);
        if (built) {
            parent_buf.appendSlice(alloc, "<!doctype html><body><script>window.got = null; addEventListener(\"message\", (e) => { window.got = e.data; });</script><iframe src=\"data:text/html;charset=utf-8,") catch { built = false; };
            appendUrlEncoded(alloc, *parent_buf, child_buf.items) catch { built = false; };
            parent_buf.appendSlice(alloc, "\"></iframe></body>") catch { built = false; };
        }

        if (built && client.setContent(parent_buf.items)) {
            if (client.waitForTrue("window.got !== null", 4000)) {
                let check_buf: std.ArrayList(u8) = .empty;
                defer check_buf.deinit(alloc);
                let chk_built = true;
                check_buf.appendSlice(alloc, "(() => { const a = JSON.parse(window.got || 'null'); const b = ") catch { chk_built = false; };
                check_buf.appendSlice(alloc, EXPECTED_WITH_LIVE_JSON) catch { chk_built = false; };
                check_buf.appendSlice(alloc, "; if (!a) return false; return Object.keys(b).every((k) => a[k] === b[k]) && Object.keys(a).length === Object.keys(b).length; })()") catch { chk_built = false; };
                if (chk_built) {
                    ok = client.evalTrue(check_buf.items);
                }
            }
        }
        checkCase("e2e_source_script_pipeline", *passed, *failed, c1, ok);
    }

    // 2
    const c2 = "an OOPIF child never runs a script inside a template";
    if (shouldRunCase(case_filter, c2)) {
        const ok = runTemplateCase(*client, alloc, false);
        checkCase("e2e_source_script_pipeline", *passed, *failed, c2, ok);
    }

    // 3
    const c3 = "a template does not stop a permitted external sibling script from running";
    if (shouldRunCase(case_filter, c3)) {
        const ok = runTemplateCase(*client, alloc, true);
        checkCase("e2e_source_script_pipeline", *passed, *failed, c3, ok);
    }

    // 4
    const c4 = "an inline module without the nonce never runs";
    if (shouldRunCase(case_filter, c4)) {
        const ok = runModuleCase(
            *client,
            alloc,
            "script-src 'nonce-ok'",
            "<script type=\"module\">parent.postMessage(\"blocked-inline\", \"*\")</script>" ++
            "<script type=\"module\" nonce=\"ok\">parent.postMessage(\"inline-ok\", \"*\")</script>",
            "[\"inline-ok\", \"done\"]",
        );
        checkCase("e2e_source_script_pipeline", *passed, *failed, c4, ok);
    }

    // 5
    const c5 = "a parser module entry is not admitted by 'strict-dynamic'";
    if (shouldRunCase(case_filter, c5)) {
        const ok = runModuleCase(
            *client,
            alloc,
            "script-src 'nonce-ok' 'strict-dynamic'",
            "<script type=\"module\" src=\"https://ks.invalid/__fixtures/oopif-csp-hop/blocked.js\"></script>" ++
            "<script type=\"module\" nonce=\"ok\" src=\"https://ks.invalid/__fixtures/oopif-csp-hop/allowed.js\"></script>",
            "[\"ran:allowed\", \"done\"]",
        );
        checkCase("e2e_source_script_pipeline", *passed, *failed, c5, ok);
    }

    // 6
    const c6 = "setDocumentContent on a synthetic origin runs the page's scripts";
    if (shouldRunCase(case_filter, c6)) {
        let ok = false;
        if (client.resetTarget()) {
            let html_buf: std.ArrayList(u8) = .empty;
            defer html_buf.deinit(alloc);
            let built = true;
            html_buf.appendSlice(alloc, "<!doctype html><body>") catch { built = false; };
            html_buf.appendSlice(alloc, SCRIPTS) catch { built = false; };
            html_buf.appendSlice(alloc, "</body>") catch { built = false; };
            if (built && client.setContent(html_buf.items)) {
                let check_buf: std.ArrayList(u8) = .empty;
                defer check_buf.deinit(alloc);
                let chk_built = true;
                check_buf.appendSlice(alloc, "(() => { const b = ") catch { chk_built = false; };
                check_buf.appendSlice(alloc, EXPECTED_JSON) catch { chk_built = false; };
                check_buf.appendSlice(alloc, "; return location.href === 'https://kitesurf.local/' && window.r && Object.keys(b).every((k) => window.r[k] === b[k]) && Object.keys(window.r).length === Object.keys(b).length; })()") catch { chk_built = false; };
                if (chk_built) {
                    ok = client.evalTrue(check_buf.items);
                }
            }
        }
        checkCase("e2e_source_script_pipeline", *passed, *failed, c6, ok);
    }

    // 7
    const c7 = "setDocumentContent enforces the markup's meta CSP";
    if (shouldRunCase(case_filter, c7)) {
        let ok = false;
        if (client.resetTarget()) {
            const html =
                "<!doctype html><head><meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'nonce-ok'\"></head>" ++
                "<body><script nonce=\"ok\">window.ran = [\"classic\"];</script><script type=\"module\" nonce=\"ok\">window.ran.push(\"module\");</script>" ++
                "<script>window.ran.push(\"blocked classic\");</script><script type=\"module\">window.ran.push(\"blocked module\");</script></body>";
            if (client.setContent(html)) {
                ok = client.evalTrue("JSON.stringify(window.ran ?? null) === JSON.stringify(['classic', 'module'])");
            }
        }
        checkCase("e2e_source_script_pipeline", *passed, *failed, c7, ok);
    }

    std.debug.print("[e2e_source_script_pipeline] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
