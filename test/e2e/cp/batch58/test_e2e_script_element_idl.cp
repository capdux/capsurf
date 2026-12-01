import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    urlEncodeAlloc,
    nowMs,
    sleepMs,
} from "./batch58_helpers";

const ORIGIN: []const u8 = "https://ks.invalid";

const WRAPPER: []const u8 =
    "var own = {" ++
    "  src: Object.getOwnPropertyDescriptor(HTMLScriptElement.prototype, \"src\")," ++
    "  type: Object.getOwnPropertyDescriptor(HTMLScriptElement.prototype, \"type\")" ++
    "};" ++
    "var create = document.createElement;" ++
    "document.createElement = function (tag) {" ++
    "  var el = create.apply(document, arguments);" ++
    "  if (String(tag).toLowerCase() !== \"script\") return el;" ++
    "  Object.defineProperties(el, {" ++
    "    src: { get: function () { return own.src.get.call(this); }, set: function (v) { own.src.set.call(this, v); } }," ++
    "    type: { get: function () { return own.type.get.call(this); }, set: function (v) { own.type.set.call(this, v); } }" ++
    "  });" ++
    "  el.setAttribute = function (name, value) {" ++
    "    if (name === \"type\") own.type.set.call(el, value);" ++
    "    else if (name === \"src\") own.src.set.call(el, value);" ++
    "    else HTMLScriptElement.prototype.setAttribute.call(el, name, value);" ++
    "  };" ++
    "  return el;" ++
    "};" ++
    "var s = document.createElement(\"script\");" ++
    "s.type = \"text/javascript\";" ++
    "s.src = \"https://ks.invalid/__fixtures/policy-script.js?tag=wrapped\";" ++
    "s.onload = function () { window.__outcome = \"load:\" + (window.__ksRan || []).join(); };" ++
    "s.onerror = function () { window.__outcome = \"error\"; };" ++
    "document.head.appendChild(s);";

fn buildDocUrl(alloc: std.mem.Allocator, body: []const u8): ([]u8)? {
    const enc = urlEncodeAlloc(alloc, body) catch return null;
    defer alloc.free(enc);
    let out: std.ArrayList(u8) = .empty;
    out.appendSlice(alloc, ORIGIN) catch return null;
    out.appendSlice(alloc, "/__fixtures/policy-doc.html?body=") catch return null;
    out.appendSlice(alloc, enc) catch return null;
    return out.toOwnedSlice(alloc) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_element_idl] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a script inserted through a consent-style createElement wrapper still loads")) {
        let ok = true;
        let body: std.ArrayList(u8) = .empty;
        defer body.deinit(alloc);
        body.appendSlice(alloc, "<script>var w = document.createElement(\"script\"); w.textContent = \"") catch {
            ok = false;
        };
        if (ok) {
            appendJsonEscaped(alloc, *body, WRAPPER) catch {
                ok = false;
            };
        }
        if (ok) {
            body.appendSlice(alloc, "\"; document.head.appendChild(w);</script>") catch {
                ok = false;
            };
        }
        if (ok) {
            if (url := buildDocUrl(alloc, body.items)) {
                defer alloc.free(url);
                ok = client.gotoLoad(url, 30000);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const t0 = nowMs();
            let got = false;
            while ((nowMs() - t0) < 20000) {
                if (client.evalTrue("typeof globalThis.__outcome === 'string'")) {
                    got = true;
                    break;
                }
                sleepMs(25);
            }
            if (!got || !client.evalTrue("globalThis.__outcome === 'load:wrapped'")) {
                ok = false;
            }
        }
        checkCase("e2e_script_element_idl", *passed, *failed, "a script inserted through a consent-style createElement wrapper still loads", ok);
    }

    if (shouldRunCase(case_filter, "src, type and async are own accessors, and async follows force async")) {
        let ok = client.resetTarget();
        const body =
            "<script id=\"p\"></script><script id=\"pa\" async src=\"https://ks.invalid/__fixtures/policy-script.js?tag=pa\"></script>" ++
            "<script>" ++
            "  var own = function (proto, name) {" ++
            "    var d = Object.getOwnPropertyDescriptor(proto, name);" ++
            "    return !!(d && d.get && d.set);" ++
            "  };" ++
            "  var created = document.createElement('script');" ++
            "  var cleared = document.createElement('script');" ++
            "  cleared.async = false;" ++
            "  var added = document.createElement('script');" ++
            "  added.setAttribute('async', '');" ++
            "  added.removeAttribute('async');" ++
            "  window.__result = {" ++
            "    own: [" ++
            "      own(HTMLScriptElement.prototype, 'src')," ++
            "      own(HTMLScriptElement.prototype, 'type')," ++
            "      own(HTMLScriptElement.prototype, 'async')," ++
            "      own(HTMLImageElement.prototype, 'src')," ++
            "      own(HTMLIFrameElement.prototype, 'src')" ++
            "    ]," ++
            "    async: [" ++
            "      document.getElementById('p').async," ++
            "      document.getElementById('pa').async," ++
            "      created.async," ++
            "      cleared.async," ++
            "      cleared.hasAttribute('async')," ++
            "      added.async" ++
            "    ]" ++
            "  };" ++
            "</script>";
        if (ok) {
            if (url := buildDocUrl(alloc, body)) {
                defer alloc.free(url);
                ok = client.gotoLoad(url, 30000);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(globalThis.__result) === JSON.stringify({own:[true,true,true,true,true],async:[false,true,true,false,false,false]})",
            );
        }
        checkCase("e2e_script_element_idl", *passed, *failed, "src, type and async are own accessors, and async follows force async", ok);
    }

    if (shouldRunCase(case_filter, "a reflected boolean ignores a page override of getAttribute")) {
        let ok = client.resetTarget();
        if (ok) {
            if (url := buildDocUrl(alloc, "")) {
                defer alloc.free(url);
                ok = client.gotoLoad(url, 30000);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { const el = document.createElement('div'); el.setAttribute('hidden', ''); el.getAttribute = () => null; return el.hidden === true; })()",
            );
        }
        checkCase("e2e_script_element_idl", *passed, *failed, "a reflected boolean ignores a page override of getAttribute", ok);
    }

    std.debug.print("[e2e_script_element_idl] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
