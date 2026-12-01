import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase, sleepMs } from "./batch59_helpers";

const ORIGIN: []const u8 = "https://ks.invalid";
const OTHER_ORIGIN: []const u8 = "https://ks-other.invalid";
const OTHER_SCRIPT: []const u8 = "https://ks-other.invalid/__fixtures/policy-script.js";

const HANDLER_BODY: []const u8 =
    "<script nonce=\"n0nce\">" ++
    "globalThis.__ksRan = [];" ++
    "const b = document.createElement(\"button\");" ++
    "b.setAttribute(\"onclick\", \"__ksRan.push('setAttribute')\");" ++
    "document.body.append(b);" ++
    "addEventListener(\"load\", () => { document.getElementById(\"p\").click(); b.click(); });" ++
    "</script>" ++
    "<button id=\"p\" onclick=\"__ksRan.push('parsed')\"></button>" ++
    "<img src=\"/__fixtures/missing.png\" onerror=\"__ksRan.push('onerror')\">";

const HANDLER_BODY_NO_NONCE: []const u8 =
    "<script>" ++
    "globalThis.__ksRan = [];" ++
    "const b = document.createElement(\"button\");" ++
    "b.setAttribute(\"onclick\", \"__ksRan.push('setAttribute')\");" ++
    "document.body.append(b);" ++
    "addEventListener(\"load\", () => { document.getElementById(\"p\").click(); b.click(); });" ++
    "</script>" ++
    "<button id=\"p\" onclick=\"__ksRan.push('parsed')\"></button>" ++
    "<img src=\"/__fixtures/missing.png\" onerror=\"__ksRan.push('onerror')\">";

fn buildDocUrl(alloc: std.mem.Allocator, csp: []const u8, body: []const u8): ([]u8)? {
    let u: std.ArrayList(u8) = .empty;
    errdefer u.deinit(alloc);
    u.appendSlice(alloc, ORIGIN) catch return null;
    u.appendSlice(alloc, "/__fixtures/policy-doc.html?") catch return null;
    if (csp.len > 0) {
        u.appendSlice(alloc, "csp=") catch return null;
        appendUrlEncoded(alloc, *u, csp) catch return null;
        u.appendSlice(alloc, "&") catch return null;
    }
    u.appendSlice(alloc, "body=") catch return null;
    appendUrlEncoded(alloc, *u, body) catch return null;
    return u.toOwnedSlice(alloc) catch return null;
}

fn buildReportOnlyDocUrl(alloc: std.mem.Allocator, csp_ro: []const u8, body: []const u8): ([]u8)? {
    let u: std.ArrayList(u8) = .empty;
    errdefer u.deinit(alloc);
    u.appendSlice(alloc, ORIGIN) catch return null;
    u.appendSlice(alloc, "/__fixtures/policy-doc.html?cspReportOnly=") catch return null;
    appendUrlEncoded(alloc, *u, csp_ro) catch return null;
    u.appendSlice(alloc, "&body=") catch return null;
    appendUrlEncoded(alloc, *u, body) catch return null;
    return u.toOwnedSlice(alloc) catch return null;
}

fn sriForSource(alloc: std.mem.Allocator, src: []const u8): ([]u8)? {
    let digest: [48]u8 = undefined;
    std.crypto.hash.sha2.Sha384.hash(src, &digest, .{});
    const prefix = "sha384-";
    const enc_len = std.base64.standard.Encoder.calcSize(digest.len);
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return null;
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], &digest);
    return out;
}

fn fixtureBodyAlloc(alloc: std.mem.Allocator, tag: []const u8): ([]u8)? {
    return std.fmt.allocPrint(
        alloc,
        "globalThis.__ksRan = (globalThis.__ksRan || []).concat([\"{s}\"]);\n",
        .{tag},
    ) catch null;
}

fn gotoFreshDoc(alloc: std.mem.Allocator, client: *CdpClient, csp: []const u8, body: []const u8): bool {
    if (!client.resetTarget()) return false;
    const url = buildDocUrl(alloc, csp, body) orelse return false;
    defer alloc.free(url);
    return client.gotoLoad(url, 30000);
}

fn ranEquals(alloc: std.mem.Allocator, client: *CdpClient, expected_json: []const u8): bool {
    const expr = std.fmt.allocPrint(
        alloc,
        "JSON.stringify(globalThis.__ksRan ?? []) === '{s}'",
        .{expected_json},
    ) catch return false;
    defer alloc.free(expr);
    return client.evalTrue(expr);
}

fn ranSortedEquals(alloc: std.mem.Allocator, client: *CdpClient, expected_json: []const u8): bool {
    const expr = std.fmt.allocPrint(
        alloc,
        "JSON.stringify([...(globalThis.__ksRan ?? [])].sort()) === '{s}'",
        .{expected_json},
    ) catch return false;
    defer alloc.free(expr);
    return client.evalTrue(expr);
}

fn appendRedirectUrl(alloc: std.mem.Allocator, out: *std.ArrayList(u8), to: []const u8): bool {
    out.appendSlice(alloc, ORIGIN) catch return false;
    out.appendSlice(alloc, "/__fixtures/loud-redirect?to=") catch return false;
    appendUrlEncoded(alloc, out, to) catch return false;
    return true;
}

fn appendCorsBounceUrl(alloc: std.mem.Allocator, out: *std.ArrayList(u8), tag: []const u8): bool {
    let target: std.ArrayList(u8) = .empty;
    defer target.deinit(alloc);
    target.appendSlice(alloc, ORIGIN) catch return false;
    target.appendSlice(alloc, "/__fixtures/policy-script.js?tag=") catch return false;
    target.appendSlice(alloc, tag) catch return false;

    let hop2: std.ArrayList(u8) = .empty;
    defer hop2.deinit(alloc);
    hop2.appendSlice(alloc, OTHER_ORIGIN) catch return false;
    hop2.appendSlice(alloc, "/__fixtures/cors-redirect?to=") catch return false;
    appendUrlEncoded(alloc, *hop2, target.items) catch return false;

    out.appendSlice(alloc, ORIGIN) catch return false;
    out.appendSlice(alloc, "/__fixtures/cors-redirect?to=") catch return false;
    appendUrlEncoded(alloc, out, hop2.items) catch return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_gate] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // 1
    const c1 = "SRI: a matching digest runs, a tampered body does not";
    if (shouldRunCase(case_filter, c1)) {
        let ok = false;
        if (src := fixtureBodyAlloc(alloc, "good")) {
            defer alloc.free(src);
            if (good := sriForSource(alloc, src)) {
                defer alloc.free(good);
                const b1 = std.fmt.allocPrint(
                    alloc,
                    "<script src=\"{s}/__fixtures/policy-script.js?tag=good\" integrity=\"{s}\" crossorigin=\"anonymous\"></script>",
                    .{ ORIGIN, good },
                ) catch "";
                defer if (b1.len > 0) alloc.free(b1);
                const b2 = std.fmt.allocPrint(
                    alloc,
                    "<script src=\"{s}/__fixtures/policy-script.js?tag=bad&extra=1\" integrity=\"{s}\" crossorigin=\"anonymous\"></script>",
                    .{ ORIGIN, good },
                ) catch "";
                defer if (b2.len > 0) alloc.free(b2);
                if (b1.len > 0 && b2.len > 0) {
                    const ok1 = gotoFreshDoc(alloc, *client, "", b1) && ranEquals(alloc, *client, "[\"good\"]");
                    const ok2 = gotoFreshDoc(alloc, *client, "", b2) && ranEquals(alloc, *client, "[]");
                    ok = ok1 && ok2;
                }
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c1, ok);
    }

    // 2
    const c2 = "SRI: integrity without crossorigin cannot be honoured";
    if (shouldRunCase(case_filter, c2)) {
        let ok = false;
        const url = OTHER_SCRIPT ++ "?tag=opaque";
        if (src := fixtureBodyAlloc(alloc, "opaque")) {
            defer alloc.free(src);
            if (digest := sriForSource(alloc, src)) {
                defer alloc.free(digest);
                const b1 = std.fmt.allocPrint(
                    alloc,
                    "<script src=\"{s}\" integrity=\"{s}\"></script>",
                    .{ url, digest },
                ) catch "";
                defer if (b1.len > 0) alloc.free(b1);
                const b2 = std.fmt.allocPrint(
                    alloc,
                    "<script src=\"{s}\" integrity=\"{s}\" crossorigin=\"anonymous\"></script>",
                    .{ url, digest },
                ) catch "";
                defer if (b2.len > 0) alloc.free(b2);
                if (b1.len > 0 && b2.len > 0) {
                    const ok1 = gotoFreshDoc(alloc, *client, "", b1) && ranEquals(alloc, *client, "[]");
                    const ok2 = gotoFreshDoc(alloc, *client, "", b2) && ranEquals(alloc, *client, "[\"opaque\"]");
                    ok = ok1 && ok2;
                }
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c2, ok);
    }

    // 3
    const c3 = "nosniff: a JSON-typed response is refused as script";
    if (shouldRunCase(case_filter, c3)) {
        const b1 = "<script src=\"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=sniffable&ct=application%2Fjson\"></script>";
        const b2 = "<script src=\"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=refused&ct=application%2Fjson&nosniff=1\"></script>";
        const ok1 = gotoFreshDoc(alloc, *client, "", b1) && ranEquals(alloc, *client, "[\"sniffable\"]");
        const ok2 = gotoFreshDoc(alloc, *client, "", b2) && ranEquals(alloc, *client, "[]");
        checkCase("e2e_script_gate", *passed, *failed, c3, ok1 && ok2);
    }

    // 4
    const c4 = "CSP header: script-src 'self' refuses a third-party host";
    if (shouldRunCase(case_filter, c4)) {
        const body = "<script src=\"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=same\"></script>";
        const ok1 = gotoFreshDoc(alloc, *client, "script-src 'self'", body) && ranEquals(alloc, *client, "[\"same\"]");
        const ok2 = gotoFreshDoc(alloc, *client, "script-src https://other.invalid", body) && ranEquals(alloc, *client, "[]");
        checkCase("e2e_script_gate", *passed, *failed, c4, ok1 && ok2);
    }

    // 5
    const c5 = "CSP header: a nonce admits inline script and nothing else";
    if (shouldRunCase(case_filter, c5)) {
        const body =
            "<script nonce=\"n0nce\">globalThis.__ksRan=[\"nonced\"];</script>" ++
            "<script>globalThis.__ksRan=(globalThis.__ksRan||[]).concat([\"injected\"]);</script>";
        const ok = gotoFreshDoc(alloc, *client, "script-src 'unsafe-inline' 'nonce-n0nce'", body) &&
            ranEquals(alloc, *client, "[\"nonced\"]");
        checkCase("e2e_script_gate", *passed, *failed, c5, ok);
    }

    // 6
    const c6 = "meta http-equiv CSP is enforced like a header policy";
    if (shouldRunCase(case_filter, c6)) {
        const b1 =
            "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'none'\">" ++
            "<script>globalThis.__ksRan=[\"inline\"];</script>" ++
            "<script src=\"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=external\"></script>";
        const b2 =
            "<script>globalThis.__ksRan=[\"inline\"];</script>" ++
            "<script src=\"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=external\"></script>";
        const ok1 = gotoFreshDoc(alloc, *client, "", b1) && ranEquals(alloc, *client, "[]");
        const ok2 = gotoFreshDoc(alloc, *client, "", b2) && ranEquals(alloc, *client, "[\"inline\",\"external\"]");
        checkCase("e2e_script_gate", *passed, *failed, c6, ok1 && ok2);
    }

    // 7
    const c7 = "report-only CSP records but never blocks";
    if (shouldRunCase(case_filter, c7)) {
        let ok = false;
        if (client.resetTarget()) {
            if (url := buildReportOnlyDocUrl(alloc, "script-src 'none'", "<script>globalThis.__ksRan=[\"reported\"];</script>")) {
                defer alloc.free(url);
                ok = client.gotoLoad(url, 30000) && ranEquals(alloc, *client, "[\"reported\"]");
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c7, ok);
    }

    // 8
    const c8 = "a runtime-inserted script is gated too";
    if (shouldRunCase(case_filter, c8)) {
        const insert =
            "<script nonce=\"n0nce\">" ++
            "var s = document.createElement(\"script\");" ++
            "s.src = \"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=chunk\";" ++
            "document.head.appendChild(s);" ++
            "</script>";
        let ok1 = gotoFreshDoc(alloc, *client, "script-src 'nonce-n0nce'", insert);
        if (ok1) {
            sleepMs(500);
            ok1 = ranEquals(alloc, *client, "[]");
        }
        let ok2 = gotoFreshDoc(alloc, *client, "script-src 'nonce-n0nce' " ++ ORIGIN, insert);
        if (ok2) {
            sleepMs(500);
            ok2 = ranEquals(alloc, *client, "[\"chunk\"]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c8, ok1 && ok2);
    }

    // 9
    const c9 = "'self' stays the committed document's origin during a pending navigation";
    if (shouldRunCase(case_filter, c9)) {
        const policy = "script-src 'nonce-n0nce' 'self'";
        const b1 =
            "<script nonce=\"n0nce\">" ++
            "location.href = \"" ++ OTHER_ORIGIN ++ "/__fixtures/status-204\";" ++
            "var s = document.createElement(\"script\");" ++
            "s.src = \"" ++ OTHER_SCRIPT ++ "?tag=xo\";" ++
            "document.head.appendChild(s);" ++
            "</script>";
        const b2 =
            "<script nonce=\"n0nce\">" ++
            "location.href = \"" ++ OTHER_ORIGIN ++ "/__fixtures/status-204\";" ++
            "var s = document.createElement(\"script\");" ++
            "s.src = \"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=self\";" ++
            "document.head.appendChild(s);" ++
            "</script>";
        let ok1 = gotoFreshDoc(alloc, *client, policy, b1);
        if (ok1) {
            sleepMs(500);
            ok1 = ranEquals(alloc, *client, "[]");
        }
        let ok2 = gotoFreshDoc(alloc, *client, policy, b2);
        if (ok2) {
            sleepMs(500);
            ok2 = ranEquals(alloc, *client, "[\"self\"]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c9, ok1 && ok2);
    }

    // 10
    const c10 = "a relative script src resolves against the URL a history traversal returns to";
    if (shouldRunCase(case_filter, c10)) {
        const body =
            "<script>" ++
            "history.pushState(null, \"\", \"/elsewhere/x\");" ++
            "history.back();" ++
            "var s = document.createElement(\"script\");" ++
            "s.src = \"policy-script.js?tag=original-dir\";" ++
            "document.head.appendChild(s);" ++
            "</script>";
        let ok = gotoFreshDoc(alloc, *client, "", body);
        if (ok) {
            sleepMs(500);
            ok = ranEquals(alloc, *client, "[\"original-dir\"]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c10, ok);
    }

    // 11
    const c11 = "a runtime-inserted script's nonce is read from the IDL property";
    if (shouldRunCase(case_filter, c11)) {
        const policy = "script-src 'nonce-n0nce'";
        const external = "s.src = \"" ++ ORIGIN ++ "/__fixtures/policy-script.js?tag=chunk\";";
        const inline_js = "s.textContent = \"globalThis.__ksRan=(globalThis.__ksRan||[]).concat([\\\"inline\\\"]);\";";
        const hows: [5][]const u8 = [
            "s.nonce = \"n0nce\";",
            "s.nonce = \"other\";",
            "s.setAttribute(\"nonce\", \"n0nce\");",
            "s.nonce = \"n0nce\";",
            "s.nonce = \"other\";",
        ];
        const bodies: [5][]const u8 = [ external, external, external, inline_js, inline_js ];
        const expects: [5][]const u8 = [ "[\"chunk\"]", "[]", "[\"chunk\"]", "[\"inline\"]", "[]" ];

        let all_ok = true;
        let idx: usize = 0;
        while (idx < 5) : (idx += 1) {
            const doc_body = std.fmt.allocPrint(
                alloc,
                "<script nonce=\"n0nce\">var s = document.createElement(\"script\");{s}{s}document.head.appendChild(s);</script>",
                .{ hows[idx], bodies[idx] },
            ) catch "";
            defer if (doc_body.len > 0) alloc.free(doc_body);
            if (doc_body.len == 0 || !gotoFreshDoc(alloc, *client, policy, doc_body)) {
                all_ok = false;
                break;
            }
            sleepMs(500);
            if (!ranEquals(alloc, *client, expects[idx])) {
                all_ok = false;
                break;
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c11, all_ok);
    }

    // 12
    const c12 = "a hash-source policy admits a runtime-inserted inline script";
    if (shouldRunCase(case_filter, c12)) {
        const inserted = "globalThis.__ksRan=(globalThis.__ksRan||[]).concat([\"inserted\"]);";
        const other_src = inserted ++ "// not this one\n";
        const insert =
            "<script nonce=\"n0nce\">" ++
            "var s = document.createElement(\"script\");" ++
            "s.textContent = \"globalThis.__ksRan=(globalThis.__ksRan||[]).concat([\\\"inserted\\\"]);\";" ++
            "document.head.appendChild(s);" ++
            "</script>";
        let ok = false;
        if (h1 := sriForSource(alloc, inserted)) {
            defer alloc.free(h1);
            if (h2 := sriForSource(alloc, other_src)) {
                defer alloc.free(h2);
                const p1 = std.fmt.allocPrint(alloc, "script-src 'nonce-n0nce' '{s}'", .{h1}) catch "";
                defer if (p1.len > 0) alloc.free(p1);
                const p2 = std.fmt.allocPrint(alloc, "script-src 'nonce-n0nce' '{s}'", .{h2}) catch "";
                defer if (p2.len > 0) alloc.free(p2);
                if (p1.len > 0 && p2.len > 0) {
                    let ok1 = gotoFreshDoc(alloc, *client, p1, insert);
                    if (ok1) {
                        sleepMs(500);
                        ok1 = ranEquals(alloc, *client, "[\"inserted\"]");
                    }
                    let ok2 = gotoFreshDoc(alloc, *client, p2, insert);
                    if (ok2) {
                        sleepMs(500);
                        ok2 = ranEquals(alloc, *client, "[]");
                    }
                    ok = ok1 && ok2;
                }
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c12, ok);
    }

    // 13
    const c13 = "<base href> is what relative script src resolves against";
    if (shouldRunCase(case_filter, c13)) {
        const body =
            "<base href=\"" ++ ORIGIN ++ "/__fixtures/nested/deeper/\">" ++
            "<script src=\"../../policy-script.js?tag=based\"></script>";
        const ok = gotoFreshDoc(alloc, *client, "", body) && ranEquals(alloc, *client, "[\"based\"]");
        checkCase("e2e_script_gate", *passed, *failed, c13, ok);
    }

    // 14
    const c14 = "CSP: a nonce does not admit inline event handler attributes";
    if (shouldRunCase(case_filter, c14)) {
        let ok = gotoFreshDoc(alloc, *client, "script-src 'nonce-n0nce'", HANDLER_BODY);
        if (ok) {
            sleepMs(200);
            ok = ranEquals(alloc, *client, "[]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c14, ok);
    }

    // 15
    const c15 = "CSP: 'unsafe-inline' still admits inline event handler attributes";
    if (shouldRunCase(case_filter, c15)) {
        let ok = gotoFreshDoc(alloc, *client, "script-src 'unsafe-inline'", HANDLER_BODY_NO_NONCE);
        if (ok) {
            sleepMs(200);
            ok = ranSortedEquals(alloc, *client, "[\"onerror\",\"parsed\",\"setAttribute\"]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c15, ok);
    }

    // 16
    const c16 = "CSP: script-src-attr governs handlers independently of script-src";
    if (shouldRunCase(case_filter, c16)) {
        let ok = gotoFreshDoc(alloc, *client, "script-src 'nonce-n0nce'; script-src-attr 'unsafe-inline'", HANDLER_BODY);
        if (ok) {
            sleepMs(200);
            ok = ranSortedEquals(alloc, *client, "[\"onerror\",\"parsed\",\"setAttribute\"]");
        }
        checkCase("e2e_script_gate", *passed, *failed, c16, ok);
    }

    // 17
    const c17 = "CSP: a parser script that redirects off the allowlist does not run";
    if (shouldRunCase(case_filter, c17)) {
        let r1: std.ArrayList(u8) = .empty;
        defer r1.deinit(alloc);
        let r2: std.ArrayList(u8) = .empty;
        defer r2.deinit(alloc);
        let ok = false;
        if (appendRedirectUrl(alloc, *r1, OTHER_SCRIPT ++ "?tag=redirected") &&
            appendRedirectUrl(alloc, *r2, ORIGIN ++ "/__fixtures/policy-script.js?tag=same-host"))
        {
            const b1 = std.fmt.allocPrint(alloc, "<script src=\"{s}\"></script>", .{r1.items}) catch "";
            defer if (b1.len > 0) alloc.free(b1);
            const b2 = std.fmt.allocPrint(alloc, "<script src=\"{s}\"></script>", .{r2.items}) catch "";
            defer if (b2.len > 0) alloc.free(b2);
            if (b1.len > 0 && b2.len > 0) {
                const ok1 = gotoFreshDoc(alloc, *client, "script-src " ++ ORIGIN ++ " 'nonce-n0nce'", b1) &&
                    ranEquals(alloc, *client, "[]");
                const ok2 = gotoFreshDoc(alloc, *client, "script-src " ++ ORIGIN ++ "/__fixtures/loud-redirect", b2) &&
                    ranEquals(alloc, *client, "[\"same-host\"]");
                ok = ok1 && ok2;
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c17, ok);
    }

    // 18
    const c18 = "CSP: a runtime-inserted script that redirects under 'strict-dynamic' runs";
    if (shouldRunCase(case_filter, c18)) {
        let r1: std.ArrayList(u8) = .empty;
        defer r1.deinit(alloc);
        let ok = false;
        if (appendRedirectUrl(alloc, *r1, ORIGIN ++ "/__fixtures/policy-script.js?tag=sd-redirect")) {
            const body = std.fmt.allocPrint(
                alloc,
                "<script nonce=\"n0nce\">" ++
                "for (const src of [\"{s}\", \"{s}/__fixtures/policy-script.js?tag=sd-fragment#v1\"]) {{" ++
                "  const s = document.createElement(\"script\"); s.src = src; document.head.append(s);" ++
                "}}" ++
                "</script>",
                .{ r1.items, ORIGIN },
            ) catch "";
            defer if (body.len > 0) alloc.free(body);
            if (body.len > 0 && gotoFreshDoc(alloc, *client, "script-src 'nonce-n0nce' 'strict-dynamic'", body)) {
                sleepMs(500);
                ok = ranSortedEquals(alloc, *client, "[\"sd-fragment\",\"sd-redirect\"]");
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c18, ok);
    }

    // 19
    const c19 = "CSP: a runtime-inserted script that redirects off the allowlist does not run";
    if (shouldRunCase(case_filter, c19)) {
        let r_off: std.ArrayList(u8) = .empty;
        defer r_off.deinit(alloc);
        let r_on: std.ArrayList(u8) = .empty;
        defer r_on.deinit(alloc);
        let ok = false;
        if (appendRedirectUrl(alloc, *r_off, OTHER_SCRIPT ++ "?tag=inserted-off") &&
            appendRedirectUrl(alloc, *r_on, ORIGIN ++ "/__fixtures/policy-script.js?tag=inserted-on"))
        {
            const body = std.fmt.allocPrint(
                alloc,
                "<script nonce=\"n0nce\">" ++
                "for (const src of [\"{s}\", \"{s}\"]) {{" ++
                "  const s = document.createElement(\"script\"); s.src = src; document.head.append(s);" ++
                "}}" ++
                "</script>",
                .{ r_off.items, r_on.items },
            ) catch "";
            defer if (body.len > 0) alloc.free(body);
            if (body.len > 0 && gotoFreshDoc(alloc, *client, "script-src " ++ ORIGIN ++ " 'nonce-n0nce'", body)) {
                sleepMs(500);
                ok = ranEquals(alloc, *client, "[\"inserted-on\"]");
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c19, ok);
    }

    // 20
    const c20 = "CSP: an inserted script or module that bounces off the allowlist and back does not run";
    if (shouldRunCase(case_filter, c20)) {
        let b_script: std.ArrayList(u8) = .empty;
        defer b_script.deinit(alloc);
        let b_mod: std.ArrayList(u8) = .empty;
        defer b_mod.deinit(alloc);
        let ok = false;
        if (appendCorsBounceUrl(alloc, *b_script, "bounced") &&
            appendCorsBounceUrl(alloc, *b_mod, "bounced-module"))
        {
            const body = std.fmt.allocPrint(
                alloc,
                "<script nonce=\"n0nce\">" ++
                "const s = document.createElement(\"script\"); s.src = \"{s}\"; document.head.append(s);" ++
                "const spec = [\"{s}\"][0]; import(spec).catch(() => {{}});" ++
                "const ok = document.createElement(\"script\"); ok.src = \"{s}/__fixtures/policy-script.js?tag=direct\"; document.head.append(ok);" ++
                "</script>",
                .{ b_script.items, b_mod.items, ORIGIN },
            ) catch "";
            defer if (body.len > 0) alloc.free(body);
            if (body.len > 0 && gotoFreshDoc(alloc, *client, "script-src " ++ ORIGIN ++ " 'nonce-n0nce'", body)) {
                sleepMs(500);
                ok = ranEquals(alloc, *client, "[\"direct\"]");
            }
        }
        checkCase("e2e_script_gate", *passed, *failed, c20, ok);
    }

    std.debug.print("[e2e_script_gate] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
