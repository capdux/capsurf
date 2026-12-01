import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch55_helpers";

const CHILD_ORIGIN = "https://oopif.invalid";
const CHILD_URL = "https://oopif.invalid/__fixtures/oopif-child-postmessage.html";

fn waitChildContextId(client: *CdpClient, timeout_ms: i64): i64? {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (id := client.findContextIdByOrigin(CHILD_ORIGIN)) {
            return id;
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) client.alloc.free(probe);
        if (id := client.findContextIdByOrigin(CHILD_ORIGIN)) {
            return id;
        }
        sleepMs(30);
    }
    return null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_post_message_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a message to a child carries the sending document's origin")) {
        let ok = false;
        if (client.enableRuntime()) {
            client.clearEvents();
            const html =
                "<!doctype html><iframe id=\"c\" src=\"" ++ CHILD_URL ++ "\"></iframe><script>" ++
                "  const frame = document.getElementById(\"c\");" ++
                "  setTimeout(() => {" ++
                "    frame.contentWindow.postMessage({ claimed: true }, \"*\");" ++
                "  }, 500);" ++
                "</script>";
            if (client.gotoDataHtml(html, 15000)) {
                if (ctx_id := waitChildContextId(*client, 15000)) {
                    const t0 = nowMs();
                    while ((nowMs() - t0) < 15000) {
                        const res = client.evaluateInContext(
                            "JSON.stringify((window.__msgs || []).map(m => m.origin))",
                            ctx_id,
                        ) catch "";
                        if (res.len > 0) {
                            defer alloc.free(res);
                            if (std.mem.indexOf(u8, res, "[\\\"null\\\"]") != null) {
                                ok = true;
                                break;
                            }
                        }
                        sleepMs(30);
                    }
                }
            }
        }
        checkCase(
            "e2e_post_message_origin",
            *passed,
            *failed,
            "a message to a child carries the sending document's origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a child's message for its own iframe does not reach its embedder")) {
        let ok = false;
        if (client.enableRuntime()) {
            client.clearEvents();
            const html =
                "<!doctype html><iframe src=\"" ++ CHILD_URL ++ "\"></iframe><script>" ++
                "  window.__got = [];" ++
                "  addEventListener(\"message\", (e) => window.__got.push(e.data));" ++
                "</script>";
            if (client.gotoDataHtml(html, 15000)) {
                if (ctx_id := waitChildContextId(*client, 15000)) {
                    const ev_res = client.evaluateInContext(
                        "(() => {" ++
                        "  const nested = document.createElement(\"iframe\");" ++
                        "  document.body.appendChild(nested);" ++
                        "  nested.contentWindow.postMessage({ nested: true }, \"*\");" ++
                        "  window.parent.postMessage({ toParent: true }, \"*\");" ++
                        "})()",
                        ctx_id,
                    ) catch "";
                    if (ev_res.len > 0) alloc.free(ev_res);

                    const t0 = nowMs();
                    while ((nowMs() - t0) < 15000) {
                        const got_res = client.evaluate("JSON.stringify(Reflect.get(window, '__got') || [])") catch "";
                        if (got_res.len > 0) {
                            defer alloc.free(got_res);
                            if (std.mem.indexOf(u8, got_res, "\\\"toParent\\\":true") != null) {
                                ok = std.mem.indexOf(u8, got_res, "\\\"nested\\\":true") == null;
                                break;
                            }
                        }
                        sleepMs(30);
                    }
                }
            }
        }
        checkCase(
            "e2e_post_message_origin",
            *passed,
            *failed,
            "a child's message for its own iframe does not reach its embedder",
            ok,
        );
    }

    std.debug.print("[e2e_post_message_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
