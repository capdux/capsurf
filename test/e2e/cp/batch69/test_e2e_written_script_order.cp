import { CdpClient, appendUrlEncoded, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch69_helpers";

fn buildWrittenScript(alloc: std.mem.Allocator, query: []const u8): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "<script src=\"/__fixtures/written-script.js?")?;
    out.appendSlice(alloc, query)?;
    out.appendSlice(alloc, "\"><\\/script>")?;
    return out.toOwnedSlice(alloc);
}

fn orderAtDcl(client: *CdpClient, writes: []const u8, expected_at_dcl: []const u8, expected_all: []const u8): bool {
    let body_buf: std.ArrayList(u8) = .empty;
    defer body_buf.deinit(client.alloc);
    body_buf.appendSlice(
        client.alloc,
        "<script>\n" ++
        "  globalThis.__written = [];\n" ++
        "  document.addEventListener(\"DOMContentLoaded\", function () {\n" ++
        "    globalThis.__atDcl = globalThis.__written.join(\",\");\n" ++
        "  });\n" ++
        "  document.write('",
    ) catch return false;
    body_buf.appendSlice(client.alloc, writes) catch return false;
    body_buf.appendSlice(client.alloc, "');\n</script>") catch return false;

    let url_buf: std.ArrayList(u8) = .empty;
    defer url_buf.deinit(client.alloc);
    url_buf.appendSlice(client.alloc, "http://127.0.0.1:8787/__fixtures/policy-doc.html?body=") catch return false;
    appendUrlEncoded(client.alloc, *url_buf, body_buf.items) catch return false;

    if (!client.gotoDomContentLoaded(url_buf.items, 30_000)) return false;

    const t0 = nowMs();
    while ((nowMs() - t0) < 30_000) {
        if (client.evalTrue("typeof globalThis.__atDcl === 'string' && globalThis.__atDcl.length > 0")) {
            let check_buf: std.ArrayList(u8) = .empty;
            defer check_buf.deinit(client.alloc);
            check_buf.appendSlice(client.alloc, "globalThis.__atDcl === '") catch return false;
            check_buf.appendSlice(client.alloc, expected_at_dcl) catch return false;
            check_buf.appendSlice(client.alloc, "' && Array.isArray(globalThis.__written) && globalThis.__written.join(',') === '") catch return false;
            check_buf.appendSlice(client.alloc, expected_all) catch return false;
            check_buf.appendSlice(client.alloc, "'") catch return false;
            return client.evalTrue(check_buf.items);
        }
        sleepMs(50);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_written_script_order] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a slow written script still runs before the one written after it")) {
        const s1 = buildWrittenScript(alloc, "tag=a&ms=800") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const s2 = buildWrittenScript(alloc, "tag=b") catch "";
        defer if (s2.len > 0) alloc.free(s2);
        let w: std.ArrayList(u8) = .empty;
        defer w.deinit(alloc);
        * = w.appendSlice(alloc, s1) catch {};
        * = w.appendSlice(alloc, s2) catch {};
        const ok = s1.len > 0 && s2.len > 0 && orderAtDcl(*client, w.items, "a,b", "a,b");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "a slow written script still runs before the one written after it",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an inline written script waits for the external one written before it")) {
        const s1 = buildWrittenScript(alloc, "tag=a&ms=500") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const inline_s = "<script>globalThis.__written.push(\"inline\")<\\/script>";
        let w: std.ArrayList(u8) = .empty;
        defer w.deinit(alloc);
        * = w.appendSlice(alloc, s1) catch {};
        * = w.appendSlice(alloc, inline_s) catch {};
        const ok = s1.len > 0 && orderAtDcl(*client, w.items, "a,inline", "a,inline");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "an inline written script waits for the external one written before it",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an inline script that a written script writes runs inside its document.write")) {
        const s1 = buildWrittenScript(alloc, "tag=a&inline=i") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const ok = s1.len > 0 && orderAtDcl(*client, s1, "a,i,a-after", "a,i,a-after");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "an inline script that a written script writes runs inside its document.write",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an inline script waits for an external script its writer wrote first")) {
        const s1 = buildWrittenScript(alloc, "tag=a&next=b&inline=i") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const ok = s1.len > 0 && orderAtDcl(*client, s1, "a,a-after,b,i", "a,a-after,b,i");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "an inline script waits for an external script its writer wrote first",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a script a written script writes runs before the writer's later siblings")) {
        const s1 = buildWrittenScript(alloc, "tag=a&next=b") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const s2 = buildWrittenScript(alloc, "tag=c") catch "";
        defer if (s2.len > 0) alloc.free(s2);
        let w: std.ArrayList(u8) = .empty;
        defer w.deinit(alloc);
        * = w.appendSlice(alloc, s1) catch {};
        * = w.appendSlice(alloc, s2) catch {};
        const ok = s1.len > 0 && s2.len > 0 && orderAtDcl(*client, w.items, "a,b,c", "a,b,c");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "a script a written script writes runs before the writer's later siblings",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an inline script a written script writes does not wait for its siblings")) {
        const s1 = buildWrittenScript(alloc, "tag=a&inline=i") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const s2 = buildWrittenScript(alloc, "tag=c") catch "";
        defer if (s2.len > 0) alloc.free(s2);
        let w: std.ArrayList(u8) = .empty;
        defer w.deinit(alloc);
        * = w.appendSlice(alloc, s1) catch {};
        * = w.appendSlice(alloc, s2) catch {};
        const ok = s1.len > 0 && s2.len > 0 && orderAtDcl(*client, w.items, "a,i,a-after,c", "a,i,a-after,c");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "an inline script a written script writes does not wait for its siblings",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "scripts a written script writes run before DOMContentLoaded")) {
        const s1 = buildWrittenScript(alloc, "tag=a&next=b") catch "";
        defer if (s1.len > 0) alloc.free(s1);
        const ok = s1.len > 0 && orderAtDcl(*client, s1, "a,b", "a,b");
        checkCase(
            "e2e_written_script_order",
            *passed,
            *failed,
            "scripts a written script writes run before DOMContentLoaded",
            ok,
        );
    }

    std.debug.print("[e2e_written_script_order] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
