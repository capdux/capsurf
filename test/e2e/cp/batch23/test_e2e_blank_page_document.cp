import { CdpClient, checkCase, shouldRunCase, nowMs } from "./batch23_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_blank_page_document] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "fresh-page-has-a-document-without-navigating")) {
        const res = client.evaluate(
            "(() => {" ++
            "  const o = { win: typeof window, doc: typeof document, body: typeof document.body, title: typeof document.title };" ++
            "  return o.win === 'object' && o.doc === 'object' && o.body === 'object' && o.title === 'string';" ++
            "})()",
        ) catch "";
        defer if (res.len > 0) alloc.free(res);
        const ok = res.len > 0 &&
            std.mem.indexOf(u8, res, "\"exceptionDetails\"") == null &&
            std.mem.indexOf(u8, res, "\"value\":true") != null;
        checkCase(
            "e2e_blank_page_document",
            *passed,
            *failed,
            "fresh-page-has-a-document-without-navigating",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "addbinding-before-any-navigate-installs-on-the-blank-page")) {
        let ok = false;
        const bind_res = client.send("Runtime.addBinding", "{\"name\":\"ksBlankBinding\"}") catch "";
        const bind_ok = bind_res.len > 0 && std.mem.indexOf(u8, bind_res, "\"error\"") == null;
        if (bind_res.len > 0) alloc.free(bind_res);

        if (bind_ok) {
            const seen_ok = client.evalTrue(
                "typeof globalThis.ksBlankBinding === 'function' && typeof window.ksBlankBinding === 'function'",
            );
            if (seen_ok) {
                const sent = (client.sendRaw(
                    client.sessionId(),
                    "Runtime.evaluate",
                    "{\"expression\":\"window.ksBlankBinding('from-blank'); null\"}",
                ) catch 0) > 0;
                if (sent) {
                    const deadline = nowMs() + 10000;
                    while (nowMs() < deadline) {
                        const frame = client.recvFrame() orelse break;
                        const is_binding = std.mem.indexOf(u8, frame, "\"Runtime.bindingCalled\"") != null &&
                            std.mem.indexOf(u8, frame, "ksBlankBinding") != null &&
                            std.mem.indexOf(u8, frame, "from-blank") != null;
                        alloc.free(frame);
                        if (is_binding) {
                            ok = true;
                            break;
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_blank_page_document",
            *passed,
            *failed,
            "addbinding-before-any-navigate-installs-on-the-blank-page",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "puppeteer-exposefunction-round-trips-with-no-navigation")) {
        let ok = false;
        const bind_res = client.send("Runtime.addBinding", "{\"name\":\"__ks_expose_cb\"}") catch "";
        const bind_ok = bind_res.len > 0 && std.mem.indexOf(u8, bind_res, "\"error\"") == null;
        if (bind_res.len > 0) alloc.free(bind_res);

        if (bind_ok) {
            const setup_ok = client.evalTrue(
                "(() => {" ++
                "  window.__ks_cbs = {};" ++
                "  window.__ks_seq = 0;" ++
                "  window.ksBlankCompute = function() {" ++
                "    const id = ++window.__ks_seq;" ++
                "    const args = Array.prototype.slice.call(arguments);" ++
                "    return new Promise(function(resolve) {" ++
                "      window.__ks_cbs[id] = resolve;" ++
                "      window.__ks_expose_cb(JSON.stringify({ id: id, args: args }));" ++
                "    });" ++
                "  };" ++
                "  return typeof window.ksBlankCompute === 'function';" ++
                "})()",
            );
            if (setup_ok) {
                const eval_id = client.sendRaw(
                    client.sessionId(),
                    "Runtime.evaluate",
                    "{\"expression\":\"window.ksBlankCompute(6, 7)\",\"returnByValue\":true,\"awaitPromise\":true}",
                ) catch 0;
                if (eval_id > 0) {
                    const deadline = nowMs() + 10000;
                    while (nowMs() < deadline) {
                        const frame = client.recvFrame() orelse break;
                        const is_binding = std.mem.indexOf(u8, frame, "\"Runtime.bindingCalled\"") != null &&
                            std.mem.indexOf(u8, frame, "__ks_expose_cb") != null;
                        const is_done = std.mem.indexOf(u8, frame, "\"value\":42") != null;
                        alloc.free(frame);
                        if (is_binding) {
                            * = client.sendRaw(
                                client.sessionId(),
                                "Runtime.evaluate",
                                "{\"expression\":\"window.__ks_cbs[1] && window.__ks_cbs[1](6 * 7); null\"}",
                            ) catch 0;
                        }
                        if (is_done) {
                            ok = true;
                            break;
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_blank_page_document",
            *passed,
            *failed,
            "puppeteer-exposefunction-round-trips-with-no-navigation",
            ok,
        );
    }

    std.debug.print("[e2e_blank_page_document] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
