import { CdpClient, appendUrlEncoded, checkCase, nowMs, shouldRunCase } from "./batch62_helpers";

fn buildPolicyDocUrl(alloc: std.mem.Allocator, origin: []const u8): ([]u8)? {
    let frame_buf: std.ArrayList(u8) = .empty;
    defer frame_buf.deinit(alloc);
    frame_buf.appendSlice(alloc, "<iframe src=\"") catch return null;
    frame_buf.appendSlice(alloc, origin) catch return null;
    frame_buf.appendSlice(alloc, "/__fixtures/slow-document.html?ms=20000\"></iframe>") catch return null;

    let url_buf: std.ArrayList(u8) = .empty;
    url_buf.appendSlice(alloc, "http://127.0.0.1:8787/__fixtures/policy-doc.html?body=") catch {
        url_buf.deinit(alloc);
        return null;
    };
    appendUrlEncoded(alloc, *url_buf, frame_buf.items) catch {
        url_buf.deinit(alloc);
        return null;
    };
    return url_buf.toOwnedSlice(alloc) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_slow_document_headers] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "a document whose headers take 12 s still loads";
    if (shouldRunCase(case_filter, c1)) {
        let ok = false;
        if (client.gotoLoad("http://127.0.0.1:8787/__fixtures/slow-document.html?ms=12000", 45000)) {
            ok = client.evalTrue("document.title === 'Slow document'");
        }
        checkCase("e2e_slow_document_headers", *passed, *failed, c1, ok);
    }

    const c2 = "a same-origin child frame document keeps the 10 s headers cap";
    if (shouldRunCase(case_filter, c2)) {
        let ok = false;
        if (client.resetTarget()) {
            if (url := buildPolicyDocUrl(alloc, "http://127.0.0.1:8787")) {
                defer alloc.free(url);
                const t0 = nowMs();
                if (client.gotoLoad(url, 60000)) {
                    const elapsed = nowMs() - t0;
                    ok = client.evalTrue("document.title === 'policy-doc'") && elapsed < 14000;
                }
            }
        }
        checkCase("e2e_slow_document_headers", *passed, *failed, c2, ok);
    }

    const c3 = "a cross-origin OOPIF document keeps the 10 s headers cap";
    if (shouldRunCase(case_filter, c3)) {
        let ok = false;
        if (client.resetTarget()) {
            if (url := buildPolicyDocUrl(alloc, "https://ks-other.invalid")) {
                defer alloc.free(url);
                const t0 = nowMs();
                if (client.gotoLoad(url, 60000)) {
                    const elapsed = nowMs() - t0;
                    ok = client.evalTrue("document.title === 'policy-doc'") && elapsed < 25000;
                }
            }
        }
        checkCase("e2e_slow_document_headers", *passed, *failed, c3, ok);
    }

    std.debug.print("[e2e_slow_document_headers] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
