import { CdpClient, checkCase, shouldRunCase, extractJsonString, unescapeJsonString } from "./batch67_helpers";

const ORIGIN: []const u8 = "http://127.0.0.1:8787";
const FIXTURE_URL: []const u8 = "http://127.0.0.1:8787/__fixtures/echo-headers.html";
const WBA_TEST_KEYID: []const u8 = "wesWX_rBb5VNY3kXerFNhqMM7ohV-MQYiE5jGyUyg_o";
const WBA_TEST_SIGNATURE_AGENT: []const u8 = "https://wba-test.kitesurf.invalid";

fn isValidSignatureJson(alloc: std.mem.Allocator, raw_escaped: []const u8): bool {
    if (raw_escaped.len == 0) return false;
    const headers_json = unescapeJsonString(alloc, raw_escaped) catch return false;
    defer alloc.free(headers_json);

    const agent = extractJsonString(headers_json, "signature-agent") orelse return false;
    const input = extractJsonString(headers_json, "signature-input") orelse return false;
    const sig = extractJsonString(headers_json, "signature") orelse return false;

    if (std.mem.indexOf(u8, agent, WBA_TEST_SIGNATURE_AGENT) == null) return false;
    if (!std.mem.startsWith(u8, sig, "sig1=:")) return false;
    if (!std.mem.endsWith(u8, sig, ":")) return false;
    if (sig.len <= 7) return false;

    if (std.mem.indexOf(u8, input, "\\\"@authority\\\" \\\"signature-agent\\\"") == null &&
        std.mem.indexOf(u8, input, "\"@authority\" \"signature-agent\"") == null)
    {
        return false;
    }
    if (std.mem.indexOf(u8, input, ";tag=\\\"web-bot-auth\\\"") == null &&
        std.mem.indexOf(u8, input, ";tag=\"web-bot-auth\"") == null)
    {
        return false;
    }
    if (std.mem.indexOf(u8, input, ";alg=\\\"ed25519\\\"") == null &&
        std.mem.indexOf(u8, input, ";alg=\"ed25519\"") == null)
    {
        return false;
    }
    if (std.mem.indexOf(u8, input, WBA_TEST_KEYID) == null) return false;
    return true;
}

fn extractSignatureFromEscaped(alloc: std.mem.Allocator, raw_escaped: []const u8): ([]u8)? {
    const unescaped = unescapeJsonString(alloc, raw_escaped) catch return null;
    defer alloc.free(unescaped);
    const sig = extractJsonString(unescaped, "signature") orelse return null;
    return alloc.dupe(u8, sig) catch null;
}

fn extractFieldFromEscaped(alloc: std.mem.Allocator, raw_escaped: []const u8, key: []const u8): ([]u8)? {
    const unescaped = unescapeJsonString(alloc, raw_escaped) catch return null;
    defer alloc.free(unescaped);
    const val = extractJsonString(unescaped, key) orelse return null;
    return alloc.dupe(u8, val) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const wba_args: [2][]const u8 = [
        "--wba-jwk={\"kty\":\"OKP\",\"crv\":\"Ed25519\",\"x\":\"7pzqD9n5DowPqQg1YpyAUxtlBeilLiLt3HqAIrdcl3c\",\"d\":\"IJvUpx56CeH9lJfzqbwqROWL9mu-i-TlEB3-_in1GjI\"}",
        "--wba-signature-agent=https://wba-test.kitesurf.invalid",
    ];
    let client = CdpClient.launchWithArgs(alloc, port, dir, &wba_args) catch |e| {
        std.debug.print("[e2e_web_bot_auth] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "web-bot-auth signs the document and subresource fetches")) {
        const nav_ok = client.gotoDomContentLoaded(FIXTURE_URL, 15_000);
        let ok = false;
        if (nav_ok) {
            const doc_res = client.evaluate("JSON.stringify(globalThis.__ks_doc_headers || null)") catch "";
            defer if (doc_res.len > 0) alloc.free(doc_res);
            const doc_val = extractJsonString(doc_res, "value") orelse "";

            const ready_res = client.evaluate("globalThis.__ks_fetch_ready") catch "";
            if (ready_res.len > 0) alloc.free(ready_res);

            const fetch_res = client.evaluate("JSON.stringify(globalThis.__ks_fetch_headers || null)") catch "";
            defer if (fetch_res.len > 0) alloc.free(fetch_res);
            const fetch_val = extractJsonString(fetch_res, "value") orelse "";

            const doc_sig = extractSignatureFromEscaped(alloc, doc_val) orelse "";
            defer if (doc_sig.len > 0) alloc.free(doc_sig);
            const fetch_sig = extractSignatureFromEscaped(alloc, fetch_val) orelse "";
            defer if (fetch_sig.len > 0) alloc.free(fetch_sig);

            ok = doc_val.len > 0 &&
                fetch_val.len > 0 &&
                std.mem.indexOf(u8, fetch_val, "\\\"error\\\"") == null &&
                isValidSignatureJson(alloc, doc_val) &&
                isValidSignatureJson(alloc, fetch_val) &&
                doc_sig.len > 0 &&
                std.mem.eql(u8, doc_sig, fetch_sig);
        }
        checkCase(
            "e2e_web_bot_auth",
            *passed,
            *failed,
            "web-bot-auth signs the document and subresource fetches",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page code cannot forge or strip the signature")) {
        const nav_ok = client.resetTarget() && client.gotoDomContentLoaded(FIXTURE_URL, 15_000);
        let ok = false;
        if (nav_ok) {
            const forged_res = client.evaluate(
                "fetch('/__fixtures/echo-headers.json', {" ++
                "  headers: {" ++
                "    'signature': 'sig1=:Zm9yZ2Vk:'," ++
                "    'signature-input': 'sig1=(\"@authority\");tag=\"web-bot-auth\"'," ++
                "    'signature-agent': '\"https://attacker.invalid\"'" ++
                "  }" ++
                "}).then((r) => r.json()).then((d) => JSON.stringify(d))",
            ) catch "";
            defer if (forged_res.len > 0) alloc.free(forged_res);
            const forged_val = extractJsonString(forged_res, "value") orelse "";
            const forged_sig = extractSignatureFromEscaped(alloc, forged_val) orelse "";
            defer if (forged_sig.len > 0) alloc.free(forged_sig);
            ok = forged_val.len > 0 &&
                !std.mem.eql(u8, forged_sig, "sig1=:Zm9yZ2Vk:") &&
                isValidSignatureJson(alloc, forged_val);
        }
        checkCase(
            "e2e_web_bot_auth",
            *passed,
            *failed,
            "page code cannot forge or strip the signature",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Fetch.continueRequest cannot strip the signature")) {
        let ok = false;
        if (client.resetTarget()) {
            client.fetch_mode = 1;
            const fetch_en = client.sendOk("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}");
            const nav_ok = fetch_en && client.gotoDomContentLoaded(FIXTURE_URL, 15_000);
            if (nav_ok) {
                const echoed_res = client.evaluate(
                    "fetch('/__fixtures/echo-headers.json').then((r) => r.json()).then((d) => JSON.stringify(d))",
                ) catch "";
                defer if (echoed_res.len > 0) alloc.free(echoed_res);
                const echoed_val = extractJsonString(echoed_res, "value") orelse "";
                const x_client = extractFieldFromEscaped(alloc, echoed_val, "x-client") orelse "";
                defer if (x_client.len > 0) alloc.free(x_client);
                ok = echoed_val.len > 0 &&
                    std.mem.eql(u8, x_client, "1") &&
                    isValidSignatureJson(alloc, echoed_val);
            }
            * = client.sendOk("Fetch.disable", "{}");
            client.fetch_mode = 0;
        }
        checkCase(
            "e2e_web_bot_auth",
            *passed,
            *failed,
            "Fetch.continueRequest cannot strip the signature",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a cross-host URL override is re-signed for the new authority")) {
        let ok = false;
        if (client.resetTarget()) {
            client.fetch_mode = 2;
            const fetch_en = client.sendOk("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}");
            const nav_ok = fetch_en && client.gotoDomContentLoaded("https://ks.invalid/__fixtures/lifecycle.html", 15_000);
            if (nav_ok) {
                const echoed_res = client.evaluate(
                    "fetch('/reroute-me.json').then((r) => r.json()).then((d) => JSON.stringify(d))",
                ) catch "";
                defer if (echoed_res.len > 0) alloc.free(echoed_res);
                const echoed_val = extractJsonString(echoed_res, "value") orelse "";
                ok = echoed_val.len > 0 && isValidSignatureJson(alloc, echoed_val);
            }
            * = client.sendOk("Fetch.disable", "{}");
            client.fetch_mode = 0;
        }
        checkCase(
            "e2e_web_bot_auth",
            *passed,
            *failed,
            "a cross-host URL override is re-signed for the new authority",
            ok,
        );
    }

    std.debug.print("[e2e_web_bot_auth] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
