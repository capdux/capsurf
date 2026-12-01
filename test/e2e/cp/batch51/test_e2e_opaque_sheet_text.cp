import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonStringUnescaped,
    extractJsonI64,
    sleepMs,
} from "./batch51_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/cors-sheet-no-attr.html";
const BARE_SHEET_PAGE: []const u8 =
    "https://ks.invalid/__fixtures/policy-doc.html?body=" ++
    "%3Clink%20rel%3D%22stylesheet%22%20href%3D%22https%3A%2F%2Fks-alt.invalid%2F__fixtures%2Fcors-sheet-bare.css%22%3E";

const HOSTILE_BODY: []const u8 =
    "<link rel=\"stylesheet\" href=\"https://ks-alt.invalid/__fixtures/cors-sheet-private-marker.css\">\n" ++
    "<p id=\"target\" data-ks-opaque=\"ks-selector-marker\">target</p>\n" ++
    "<script>\n" ++
    "var s = (window.__ksState = { leak: false, sel: false, then: false, push: false, shadow: false });\n" ++
    "var hooks = (window.__ksHooks = { charCode: 0, encodeInto: 0, set: 0, installed: {} });\n" ++
    "function thenHook() {\n" ++
    "  s.then = true;\n" ++
    "  if (JSON.stringify((this && this.sheet && this.sheet.rules) || \"\").indexOf(\"ks-opaque-sheet-marker\") >= 0) s.leak = true;\n" ++
    "}\n" ++
    "Object.defineProperty(Object.prototype, \"then\", { configurable: true, get: thenHook });\n" ++
    "var push = Array.prototype.push;\n" ++
    "function pushHook() {\n" ++
    "  s.push = true;\n" ++
    "  if ([].some.call(arguments, function (a) { return typeof a === \"string\" && a.indexOf(\"ks-selector-marker\") >= 0; })) s.sel = true;\n" ++
    "  return push.apply(this, arguments);\n" ++
    "}\n" ++
    "Array.prototype.push = pushHook;\n" ++
    "var dom = globalThis[Symbol.for(\"kitesurf.internals\")].domDebug;\n" ++
    "function matchesHook(nodeId, selector) { s.shadow = true; return true; }\n" ++
    "dom.matchesInSubtreeBytes = matchesHook;\n" ++
    "hooks.installed.matchesInSubtreeBytes = dom.matchesInSubtreeBytes === matchesHook;\n" ++
    "var charCodeAt = String.prototype.charCodeAt;\n" ++
    "String.prototype.charCodeAt = function (index) {\n" ++
    "  hooks.charCode++;\n" ++
    "  if (typeof this === \"string\" && this.indexOf(\"ks-selector-marker\") >= 0) s.sel = true;\n" ++
    "  return charCodeAt.call(this, index);\n" ++
    "};\n" ++
    "hooks.installed.charCodeAt = String.prototype.charCodeAt !== charCodeAt;\n" ++
    "if (typeof TextEncoder.prototype.encodeInto === \"function\") {\n" ++
    "  var encodeInto = TextEncoder.prototype.encodeInto;\n" ++
    "  TextEncoder.prototype.encodeInto = function (text, view) {\n" ++
    "    hooks.encodeInto++;\n" ++
    "    if (typeof text === \"string\" && text.indexOf(\"ks-selector-marker\") >= 0) s.sel = true;\n" ++
    "    return encodeInto.call(this, text, view);\n" ++
    "  };\n" ++
    "  hooks.installed.encodeInto = TextEncoder.prototype.encodeInto !== encodeInto;\n" ++
    "}\n" ++
    "var setBytes = Uint8Array.prototype.set;\n" ++
    "var MARKER = [107, 115, 45, 115, 101, 108, 101, 99, 116, 111, 114, 45, 109, 97, 114, 107, 101, 114];\n" ++
    "function hasMarker(bytes) {\n" ++
    "  if (!bytes || bytes.length > 4096) return false;\n" ++
    "  for (var i = 0; i + MARKER.length <= bytes.length; i++) {\n" ++
    "    var hit = true;\n" ++
    "    for (var j = 0; j < MARKER.length; j++) {\n" ++
    "      if (bytes[i + j] !== MARKER[j]) { hit = false; break; }\n" ++
    "    }\n" ++
    "    if (hit) return true;\n" ++
    "  }\n" ++
    "  return false;\n" ++
    "}\n" ++
    "Uint8Array.prototype.set = function (source, offset) {\n" ++
    "  hooks.set++;\n" ++
    "  if (hasMarker(source)) s.sel = true;\n" ++
    "  return setBytes.call(this, source, offset);\n" ++
    "};\n" ++
    "hooks.installed.set = Uint8Array.prototype.set !== setBytes;\n" ++
    "</script>";

fn isUriUnreserved(c: u8): bool {
    return (c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '!' ||
        c == '~' || c == '*' || c == '\'' || c == '(' || c == ')';
}

fn buildPolicyDocUrl(alloc: std.mem.Allocator, body: []const u8): ([]u8)? {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=") catch return null;
    const hex = "0123456789ABCDEF";
    for (c of body) {
        if (isUriUnreserved(c)) {
            out.append(alloc, c) catch return null;
        } else {
            let esc: [3]u8 = [ '%', hex[c >> 4], hex[c & 0x0f] ];
            out.appendSlice(alloc, &esc) catch return null;
        }
    }
    return out.toOwnedSlice(alloc) catch null;
}

fn opaqueSheetText(client: *CdpClient, alloc: std.mem.Allocator, use_filter: bool, page_url: []const u8): ([]u8)? {
    if (!client.gotoLoad(page_url, 30_000)) return null;

    if (use_filter) {
        const fres = client.send(
            "Kitesurf.setOutboundFilters",
            "{\"rejectRequestPattern\":[\"^https://ks-alt\\\\.invalid/\"]}",
        ) catch return null;
        alloc.free(fres);
    }

    client.clearEvents();
    const dom_en = client.send("DOM.enable", "{}") catch return null;
    alloc.free(dom_en);
    const css_en = client.send("CSS.enable", "{}") catch return null;
    alloc.free(css_en);

    let sheet_id_buf: [128]u8 = undefined;
    let sheet_id_len: usize = 0;

    let i: usize = 0;
    while (i < 40 && sheet_id_len == 0) : (i += 1) {
        if (ev := client.findEvent("\"CSS.styleSheetAdded\"", "https://ks-alt.invalid/")) {
            if (sid := extractJsonString(ev, "styleSheetId")) {
                const n = @min(sid.len, sheet_id_buf.len);
                @memcpy(sheet_id_buf[0..n], sid[0..n]);
                sheet_id_len = n;
                break;
            }
        }
        const probe = client.evaluate("document.readyState") catch "";
        if (probe.len > 0) alloc.free(probe);
        sleepMs(100);
    }

    if (sheet_id_len == 0) return null;

    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"styleSheetId\":\"{s}\"}}",
        .{sheet_id_buf[0..sheet_id_len]},
    ) catch return null;

    const text_res = client.send("CSS.getStyleSheetText", params) catch return null;
    defer alloc.free(text_res);

    if (use_filter) {
        const reset_res = client.send(
            "Kitesurf.setOutboundFilters",
            "{\"rejectRequestPattern\":[]}",
        ) catch null;
        if (r := reset_res) alloc.free(r);
    }

    return extractJsonStringUnescaped(alloc, text_res, "text");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_opaque_sheet_text] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the engine reads an opaque sheet's text through the connection's gateway")) {
        let ok = false;
        if (txt := opaqueSheetText(*client, alloc, false, PAGE)) {
            defer alloc.free(txt);
            ok = std.mem.indexOf(u8, txt, "{") != null;
        }
        checkCase(
            "e2e_opaque_sheet_text",
            *passed,
            *failed,
            "the engine reads an opaque sheet's text through the connection's gateway",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the engine reads an opaque sheet's text when its server sends no ACAO")) {
        let ok = false;
        if (txt := opaqueSheetText(*client, alloc, false, BARE_SHEET_PAGE)) {
            defer alloc.free(txt);
            ok = std.mem.indexOf(u8, txt, "{") != null;
        }
        checkCase(
            "e2e_opaque_sheet_text",
            *passed,
            *failed,
            "the engine reads an opaque sheet's text when its server sends no ACAO",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an outbound filter also applies to the engine's opaque-sheet fetch")) {
        let ok = false;
        if (txt := opaqueSheetText(*client, alloc, true, PAGE)) {
            defer alloc.free(txt);
            ok = txt.len == 0;
        }
        checkCase(
            "e2e_opaque_sheet_text",
            *passed,
            *failed,
            "an outbound filter also applies to the engine's opaque-sheet fetch",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an opaque sheet's rules never pass through a page hook")) {
        let ok = false;
        if (hostile_url := buildPolicyDocUrl(alloc, HOSTILE_BODY)) {
            defer alloc.free(hostile_url);
            if (client.gotoLoad(hostile_url, 30_000)) {
                const css_en = client.send("CSS.enable", "{}") catch "";
                if (css_en.len > 0) alloc.free(css_en);
                if (doc_res := client.send("DOM.getDocument", "{}") catch null) {
                    defer alloc.free(doc_res);
                    if (root_id := extractJsonI64(doc_res, "nodeId")) {
                        let q_buf: [128]u8 = undefined;
                        const q_params = std.fmt.bufPrint(
                            &q_buf,
                            "{{\"nodeId\":{d},\"selector\":\"#target\"}}",
                            .{root_id},
                        ) catch "";
                        if (q_params.len > 0) {
                            if (q_res := client.send("DOM.querySelector", q_params) catch null) {
                                defer alloc.free(q_res);
                                if (node_id := extractJsonI64(q_res, "nodeId")) {
                                    let m_buf: [128]u8 = undefined;
                                    const m_params = std.fmt.bufPrint(
                                        &m_buf,
                                        "{{\"nodeId\":{d}}}",
                                        .{node_id},
                                    ) catch "";
                                    if (m_params.len > 0) {
                                        if (m_res := client.send("CSS.getMatchedStylesForNode", m_params) catch null) {
                                            defer alloc.free(m_res);
                                            const has_marker = std.mem.indexOf(u8, m_res, "ks-opaque-sheet-marker") != null;
                                            const hooks_ok = client.evalTrue(
                                                "(() => {" ++
                                                "  const s = window.__ksState;" ++
                                                "  const ins = window.__ksHooks && window.__ksHooks.installed;" ++
                                                "  return !!s && !!ins" ++
                                                "    && s.leak === false && s.sel === false && s.then === true && s.push === true && s.shadow === false" ++
                                                "    && ins.matchesInSubtreeBytes === true && ins.charCodeAt === true && ins.encodeInto === true && ins.set === true;" ++
                                                "})()",
                                            );
                                            ok = has_marker && hooks_ok;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_opaque_sheet_text",
            *passed,
            *failed,
            "an opaque sheet's rules never pass through a page hook",
            ok,
        );
    }

    std.debug.print("[e2e_opaque_sheet_text] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
