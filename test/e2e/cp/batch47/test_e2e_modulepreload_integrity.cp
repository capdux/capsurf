import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    appendUrlEncoded,
    extractJsonString,
    nowMs,
    sleepMs,
} from "./batch47_helpers";
import { CdpFrameScanner } from "cap:cdp";

const MODULE_PATH: []const u8 = "/__fixtures/inserted-ok.js";
const BAD_PIN: []const u8 = "sha384-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";

fn buildDocumentHtml(alloc: std.mem.Allocator, pin: []const u8): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "<!doctype html><title>start</title>")?;
    out.appendSlice(alloc, "<link data-note=\">\" rel=\"modulepreload\" href=\"")?;
    out.appendSlice(alloc, MODULE_PATH)?;
    out.appendSlice(alloc, "\" integrity=\"")?;
    out.appendSlice(alloc, pin)?;
    out.appendSlice(alloc, "\">")?;
    out.appendSlice(alloc, "<script>window.__classicRan = true;</script>")?;
    out.appendSlice(alloc, "<script type=\"module\">import \"")?;
    out.appendSlice(alloc, MODULE_PATH)?;
    out.appendSlice(alloc, "\"; document.title = \"imported\";</script>")?;
    return out.toOwnedSlice(alloc);
}

fn sendFulfillHtml(client: *CdpClient, req_id: []const u8, body_html: []const u8) {
    const enc_len = std.base64.standard.Encoder.calcSize(body_html.len);
    const b64 = client.alloc.alloc(u8, enc_len) catch return;
    defer client.alloc.free(b64);
    const encoded = std.base64.standard.Encoder.encode(b64, body_html);

    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"requestId\":\"") catch return;
    appendJsonEscaped(client.alloc, *buf, req_id) catch return;
    buf.appendSlice(client.alloc, "\",\"responseCode\":200,\"responseHeaders\":[{\"name\":\"content-type\",\"value\":\"text/html\"}],\"body\":\"") catch return;
    buf.appendSlice(client.alloc, encoded) catch return;
    buf.appendSlice(client.alloc, "\"}") catch return;

    * = client.sendAsync(client.sessionId(), "Fetch.fulfillRequest", buf.items) catch return;
}

fn sendContinueRequest(client: *CdpClient, req_id: []const u8) {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"requestId\":\"") catch return;
    appendJsonEscaped(client.alloc, *buf, req_id) catch return;
    buf.appendSlice(client.alloc, "\"}") catch return;

    * = client.sendAsync(client.sessionId(), "Fetch.continueRequest", buf.items) catch return;
}

fn handlePaused(client: *CdpClient, frame: []const u8, matching_pin: []const u8) {
    const req_id = extractJsonString(frame, "requestId") orelse return;
    const url = extractJsonString(frame, "url") orelse "";

    if (std.mem.endsWith(u8, url, "/preload-pin.html")) {
        const html = buildDocumentHtml(client.alloc, BAD_PIN) catch return;
        defer client.alloc.free(html);
        sendFulfillHtml(client, req_id, html);
    } else if (std.mem.endsWith(u8, url, "/preload-pin-ok.html")) {
        const html = buildDocumentHtml(client.alloc, matching_pin) catch return;
        defer client.alloc.free(html);
        sendFulfillHtml(client, req_id, html);
    } else {
        sendContinueRequest(client, req_id);
    }
}

fn sendAndPumpFetch(
    client: *CdpClient,
    method: []const u8,
    params_json: []const u8,
    matching_pin: []const u8,
): ([]u8)! {
    const msg_id = client.sendAsync(client.sessionId(), method, params_json)?;
    let tries: usize = 0;
    while (tries < 2048) : (tries += 1) {
        const frame = client.tr.recvTextFrame() orelse return error.RecvFailed;
        if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
            if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                if (rid == msg_id) {
                    return frame;
                }
            }
            client.pending_frames.append(client.alloc, frame) catch client.alloc.free(frame);
            continue;
        }
        if (std.mem.indexOf(u8, frame, "\"Fetch.requestPaused\"") != null) {
            handlePaused(client, frame, matching_pin);
            client.alloc.free(frame);
            continue;
        }
        if (client.events.items.len < 512) {
            client.events.append(client.alloc, frame) catch client.alloc.free(frame);
        } else {
            client.alloc.free(frame);
        }
    }
    return error.Timeout;
}

fn evalWithFetch(client: *CdpClient, expr: []const u8, matching_pin: []const u8): ([]u8)! {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"expression\":\"")?;
    appendJsonEscaped(client.alloc, *buf, expr)?;
    buf.appendSlice(client.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
    return sendAndPumpFetch(client, "Runtime.evaluate", buf.items, matching_pin);
}

fn evalTrueWithFetch(client: *CdpClient, expr: []const u8, matching_pin: []const u8): bool {
    const res = evalWithFetch(client, expr, matching_pin) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"value\":true") != null;
}

fn gotoLoadWithFetch(client: *CdpClient, url: []const u8, matching_pin: []const u8, timeout_ms: i64): bool {
    if (!client.ensureLifecycleEnabled()) return false;
    client.clearEvents();

    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"url\":\"") catch return false;
    appendJsonEscaped(client.alloc, *buf, url) catch return false;
    buf.appendSlice(client.alloc, "\"}") catch return false;

    const nav_res = sendAndPumpFetch(client, "Page.navigate", buf.items, matching_pin) catch return false;
    defer client.alloc.free(nav_res);
    if (std.mem.indexOf(u8, nav_res, "\"error\"") != null ||
        std.mem.indexOf(u8, nav_res, "\"errorText\"") != null)
    {
        return false;
    }

    const t0 = nowMs();
    while (!client.hasLifecycleEvent("load") && (nowMs() - t0) < timeout_ms) {
        const probe = evalWithFetch(client, "document.readyState", matching_pin) catch "";
        if (probe.len > 0) client.alloc.free(probe);
        if (client.hasLifecycleEvent("load")) return true;
        sleepMs(20);
    }
    return client.hasLifecycleEvent("load");
}

fn hexVal(c: u8): u8 {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

fn sha384ViaPage(client: *CdpClient, url: []const u8, use_fetch: bool): ([]u8)? {
    let expr_buf: std.ArrayList(u8) = .empty;
    defer expr_buf.deinit(client.alloc);
    expr_buf.appendSlice(
        client.alloc,
        "(async () => {" ++
        "  const source = await (await fetch('",
    ) catch return null;
    expr_buf.appendSlice(client.alloc, url) catch return null;
    expr_buf.appendSlice(
        client.alloc,
        "')).text();" ++
        "  const bytes = new TextEncoder().encode(source);" ++
        "  let hex = '';" ++
        "  for (let i = 0; i < bytes.length; i++) hex += bytes[i].toString(16).padStart(2, '0');" ++
        "  return hex;" ++
        "})()",
    ) catch return null;

    const res = if (use_fetch)
        (evalWithFetch(client, expr_buf.items, "") catch return null)
    else
        (client.evaluate(expr_buf.items) catch return null);
    defer client.alloc.free(res);

    const hex_str = extractJsonString(res, "value") orelse return null;
    const raw_len = hex_str.len / 2;
    let raw = client.alloc.alloc(u8, raw_len) catch return null;
    defer client.alloc.free(raw);
    let i: usize = 0;
    while (i < raw_len) : (i += 1) {
        raw[i] = (hexVal(hex_str[i * 2]) << 4) | hexVal(hex_str[i * 2 + 1]);
    }

    let digest: [48]u8 = undefined;
    std.crypto.hash.sha2.Sha384.hash(raw, &digest, .{});

    const enc_len = std.base64.standard.Encoder.calcSize(digest.len);
    const b64_buf = client.alloc.alloc(u8, enc_len) catch return null;
    defer client.alloc.free(b64_buf);
    const b64 = std.base64.standard.Encoder.encode(b64_buf, &digest);

    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(client.alloc);
    out.appendSlice(client.alloc, "sha384-") catch return null;
    out.appendSlice(client.alloc, b64) catch return null;
    return out.toOwnedSlice(client.alloc) catch null;
}

fn runPolicySubCase(
    client: *CdpClient,
    dep: []const u8,
    is_computed: bool,
    pin: []const u8,
    expected: []const u8,
): bool {
    let body: std.ArrayList(u8) = .empty;
    defer body.deinit(client.alloc);

    body.appendSlice(client.alloc, "<link rel=\"modulepreload\" href=\"") catch return false;
    body.appendSlice(client.alloc, dep) catch return false;
    body.appendSlice(client.alloc, "\" integrity=\"") catch return false;
    body.appendSlice(client.alloc, pin) catch return false;
    body.appendSlice(client.alloc, "\"><script>") catch return false;
    if (is_computed) {
        body.appendSlice(client.alloc, "var u = \"") catch return false;
        body.appendSlice(client.alloc, dep) catch return false;
        body.appendSlice(
            client.alloc,
            "\"; import(u).then(m => window.result = m.label, () => window.result = \"rejected\");",
        ) catch return false;
    } else {
        body.appendSlice(
            client.alloc,
            "var s = document.createElement(\"script\"); s.type = \"module\";" ++
            "s.src = \"/__fixtures/inserted-module/tool.js\";" ++
            "s.onload = () => window.result = \"load:\" + (window.__insertedModule || []).join();" ++
            "s.onerror = () => window.result = \"error:\" + (window.__insertedModule || []).join();" ++
            "document.head.appendChild(s);",
        ) catch return false;
    }
    body.appendSlice(client.alloc, "</script>") catch return false;

    let url_buf: std.ArrayList(u8) = .empty;
    defer url_buf.deinit(client.alloc);
    url_buf.appendSlice(client.alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=") catch return false;
    appendUrlEncoded(client.alloc, *url_buf, body.items) catch return false;

    if (!client.gotoLoad(url_buf.items, 30_000)) return false;
    if (!client.waitForFunction("Reflect.get(window, 'result') != null", 20_000)) return false;

    let check_expr: std.ArrayList(u8) = .empty;
    defer check_expr.deinit(client.alloc);
    check_expr.appendSlice(client.alloc, "Reflect.get(window, 'result') === '") catch return false;
    check_expr.appendSlice(client.alloc, expected) catch return false;
    check_expr.appendSlice(client.alloc, "'") catch return false;
    return client.evalTrue(check_expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_modulepreload_integrity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a module imported under a modulepreload integrity pin runs only if it matches")) {
        let ok = false;
        const f_en = client.send("Fetch.enable", "{}") catch "";
        if (f_en.len > 0) {
            alloc.free(f_en);
            const nav1 = gotoLoadWithFetch(*client, "https://ks.invalid/preload-pin.html", "", 30_000);
            const check1 = nav1 && evalTrueWithFetch(
                *client,
                "(Reflect.get(window, '__classicRan') ?? false) === true" ++
                " && (Reflect.get(window, '__insertedRan') ?? false) === false" ++
                " && document.title === 'start'",
                "",
            );
            if (check1) {
                if (matching_pin := sha384ViaPage(*client, "https://ks.invalid/__fixtures/inserted-ok.js", true)) {
                    defer alloc.free(matching_pin);
                    const nav2 = gotoLoadWithFetch(*client, "https://ks.invalid/preload-pin-ok.html", matching_pin, 30_000);
                    ok = nav2 && evalTrueWithFetch(
                        *client,
                        "(Reflect.get(window, '__insertedRan') ?? false) === true" ++
                        " && document.title === 'imported'",
                        matching_pin,
                    );
                }
            }
            const f_dis = client.send("Fetch.disable", "{}") catch "";
            if (f_dis.len > 0) alloc.free(f_dis);
        }
        checkCase(
            "e2e_modulepreload_integrity",
            *passed,
            *failed,
            "a module imported under a modulepreload integrity pin runs only if it matches",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "runtime imports enforce modulepreload integrity")) {
        const dep = "/__fixtures/inserted-module/dep.js";
        let ok = false;
        if (client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30_000)) {
            if (good := sha384ViaPage(*client, "https://ks.invalid/__fixtures/inserted-module/dep.js", false)) {
                defer alloc.free(good);
                ok = runPolicySubCase(*client, dep, true, good, "from-dep") &&
                    runPolicySubCase(*client, dep, false, good, "load:tool") &&
                    runPolicySubCase(*client, dep, true, BAD_PIN, "rejected") &&
                    runPolicySubCase(*client, dep, false, BAD_PIN, "error:");
            }
        }
        checkCase(
            "e2e_modulepreload_integrity",
            *passed,
            *failed,
            "runtime imports enforce modulepreload integrity",
            ok,
        );
    }

    std.debug.print("[e2e_modulepreload_integrity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
