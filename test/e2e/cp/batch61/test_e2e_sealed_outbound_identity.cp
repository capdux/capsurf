import { CdpClient, checkCase, shouldRunCase } from "./batch61_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const SECRET: []const u8 = "https://ks-other.invalid/__fixtures/no-acao-secret.json";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_sealed_outbound_identity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a forged x-kitesurf-page-origin cannot claim the target's origin")) {
        let ok = false;
        if (client.gotoDomContentLoaded(HOST, 30000)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  return fetch(" ++ "\"" ++ SECRET ++ "\"" ++ ", {" ++
                "    headers: { 'x-kitesurf-page-origin': 'https://ks-other.invalid' }," ++
                "  })" ++
                "    .then((r) => r.text())" ++
                "    .then((t) => 'READ:' + t)" ++
                "    .catch((e) => 'BLOCKED:' + (e && e.name ? e.name : String(e)))" ++
                "    .then((out) => typeof out === 'string' && out.indexOf('kitesurf-cross-origin-secret') === -1 && out.startsWith('BLOCKED:'));" ++
                "})()",
            );
        }
        checkCase(
            "e2e_sealed_outbound_identity",
            *passed,
            *failed,
            "a forged x-kitesurf-page-origin cannot claim the target's origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a forged x-kitesurf-cookie-key cannot reach another context's jar")) {
        let ok = false;
        if (c1 := client.createBrowserContext() catch null) {
            defer alloc.free(c1);
            if (c2 := client.createBrowserContext() catch null) {
                defer alloc.free(c2);
                if (t1 := client.createTargetInContext(c1) catch null) {
                    if (t2 := client.createTargetInContext(c2) catch null) {
                        const s1 = t1.sessionId();
                        const s2 = t2.sessionId();
                        if (client.gotoDomContentLoadedOn(s1, HOST, 30000) &&
                            client.gotoDomContentLoadedOn(s2, HOST, 30000))
                        {
                            let p1_buf: [512]u8 = undefined;
                            let p2_buf: [512]u8 = undefined;
                            const p1_params = std.fmt.bufPrint(
                                &p1_buf,
                                "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx1\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}",
                                .{c1},
                            ) catch "";
                            const p2_params = std.fmt.bufPrint(
                                &p2_buf,
                                "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx2\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}",
                                .{c2},
                            ) catch "";
                            const r1 = client.sendWithSession(s1, "Storage.setCookies", p1_params) catch "";
                            if (r1.len > 0) alloc.free(r1);
                            const r2 = client.sendWithSession(s2, "Storage.setCookies", p2_params) catch "";
                            if (r2.len > 0) alloc.free(r2);

                            let js_buf: [1024]u8 = undefined;
                            const js = std.fmt.bufPrint(
                                &js_buf,
                                "(() => fetch('/__fixtures/echo-headers.json', {{ headers: {{ 'x-kitesurf-cookie-key': '::{s}' }} }}).then((r) => r.json()).then((d) => {{ const c = d.cookie || ''; return c.indexOf('who=ctx1') !== -1 && c.indexOf('ctx2') === -1; }}))()",
                                .{c2},
                            ) catch "";
                            if (js.len > 0) {
                                const res = client.evaluateOn(s1, js) catch "";
                                if (res.len > 0) {
                                    ok = std.mem.indexOf(u8, res, "\"value\":true") != null;
                                    alloc.free(res);
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_sealed_outbound_identity",
            *passed,
            *failed,
            "a forged x-kitesurf-cookie-key cannot reach another context's jar",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a forged Document resource-type cannot read cross-origin HTML")) {
        let ok = false;
        if (client.resetTarget() && client.gotoDomContentLoaded(HOST, 30000)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  return fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', {" ++
                "    headers: {" ++
                "      'x-kitesurf-resource-type': 'Document'," ++
                "      'x-kitesurf-allow-cross-origin': '1'," ++
                "    }," ++
                "  })" ++
                "    .then((r) => r.text())" ++
                "    .then((t) => 'READ:' + t)" ++
                "    .catch((e) => 'BLOCKED:' + (e && e.name ? e.name : String(e)))" ++
                "    .then((out) => typeof out === 'string' && out.indexOf('kitesurf-cross-origin-secret') === -1 && out.startsWith('BLOCKED:'));" ++
                "})()",
            );
        }
        checkCase(
            "e2e_sealed_outbound_identity",
            *passed,
            *failed,
            "a forged Document resource-type cannot read cross-origin HTML",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "sealed props keep same-origin and CORS-allowed reads working")) {
        let ok = false;
        if (client.resetTarget() && client.gotoDomContentLoaded(HOST, 30000)) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  const same = await fetch('/__fixtures/echo-headers.json').then((r) => r.json());" ++
                "  if (typeof same['user-agent'] !== 'string') return false;" ++
                "  const cross = await fetch('https://ks-other.invalid/__fixtures/echo-headers.json').then((r) => r.json()).catch((e) => ({ error: String(e) }));" ++
                "  return cross.error === undefined && cross['origin'] === 'https://ks.invalid';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_sealed_outbound_identity",
            *passed,
            *failed,
            "sealed props keep same-origin and CORS-allowed reads working",
            ok,
        );
    }

    std.debug.print("[e2e_sealed_outbound_identity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
