import { CdpClient, checkCase, shouldRunCase } from "./batch53_helpers";

fn buildDocDataUrl(alloc: std.mem.Allocator, page_rule: []const u8): ([]u8)? {
    let html: std.ArrayList(u8) = .empty;
    defer html.deinit(alloc);

    html.appendSlice(alloc, "<!doctype html><html><head><style>") catch return null;
    html.appendSlice(alloc, page_rule) catch return null;
    html.appendSlice(alloc, "\n body { margin: 0; font: 16px sans-serif }</style></head><body>") catch return null;

    let i: u32 = 0;
    while (i < 40) : (i += 1) {
        let p_buf: [64]u8 = undefined;
        const p = std.fmt.bufPrint(&p_buf, "<p style=\"height:100px;margin:0\">block {d}</p>", .{i}) catch return null;
        html.appendSlice(alloc, p) catch return null;
    }
    html.appendSlice(alloc, "</body></html>") catch return null;

    const enc_len = std.base64.standard.Encoder.calcSize(html.items.len);
    const prefix = "data:text/html;base64,";
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return null;
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], html.items);
    return out;
}

fn pdfPageCountForRule(alloc: std.mem.Allocator, client: *CdpClient, page_rule: []const u8): u32 {
    const url = buildDocDataUrl(alloc, page_rule) orelse return 0;
    defer alloc.free(url);
    if (!client.navigate(url)) return 0;
    if (!client.waitForTrue("document.readyState === 'interactive' || document.readyState === 'complete'", 10000)) {
        return 0;
    }
    return client.printToPdfPages("{\"paperWidth\":8.5,\"paperHeight\":11}");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pdf_page_margins] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "@page margins shrink the content box and add pages")) {
        const c_default = pdfPageCountForRule(alloc, *client, "");
        const c_margin = pdfPageCountForRule(alloc, *client, "@page { margin: 2in }");
        const ok = c_default == 4 && c_margin == 7;
        if (!ok) {
            std.debug.print("[e2e_pdf_page_margins] counts: default={d} (exp 4), margin2in={d} (exp 7)\n", .{ c_default, c_margin });
        }
        checkCase(
            "e2e_pdf_page_margins",
            *passed,
            *failed,
            "@page margins shrink the content box and add pages",
            ok,
        );
    }

    std.debug.print("[e2e_pdf_page_margins] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
