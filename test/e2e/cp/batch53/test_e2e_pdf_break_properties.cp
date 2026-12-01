import { CdpClient, checkCase, shouldRunCase } from "./batch53_helpers";

const ZERO_MARGIN_PARAMS: []const u8 =
    "{\"marginTop\":0,\"marginBottom\":0,\"marginLeft\":0,\"marginRight\":0,\"paperWidth\":8.5,\"paperHeight\":11}";

fn pdfPageCount(client: *CdpClient, html: []const u8): u32 {
    if (!client.setContent(html)) return 0;
    return client.printToPdfPages(ZERO_MARGIN_PARAMS);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pdf_break_properties] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "break-before:page forces one PDF page per section")) {
        const html =
            "<style>" ++
            "  body { margin: 0; font: 16px/1.5 sans-serif; }" ++
            "  section { height: 400px; break-before: page; background: #eee; }" ++
            "  section:first-of-type { break-before: auto; }" ++
            "  .keep { height: 300px; break-inside: avoid; background: #cde; }" ++
            "</style>" ++
            "<section>one</section>" ++
            "<section>two</section>" ++
            "<section>three</section>" ++
            "<div class=\"keep\">keep-together</div>";
        const pages = pdfPageCount(*client, html);
        const ok = pages == 3;
        if (!ok) {
            std.debug.print("[e2e_pdf_break_properties] break-before pages={d} (expected 3)\n", .{pages});
        }
        checkCase(
            "e2e_pdf_break_properties",
            *passed,
            *failed,
            "break-before:page forces one PDF page per section",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "break-inside:avoid moves blocks the heuristic would cut")) {
        const html =
            "<style>" ++
            "  body { margin: 0; }" ++
            "  .filler { height: 500px; background: #eee; }" ++
            "  .keep { height: 600px; break-inside: avoid; background: #cde; }" ++
            "  .keep + .keep { background: #dec; }" ++
            "</style>" ++
            "<div class=\"filler\"></div>" ++
            "<div class=\"keep\"></div>" ++
            "<div class=\"keep\"></div>";
        const pages = pdfPageCount(*client, html);
        const ok = pages == 3;
        if (!ok) {
            std.debug.print("[e2e_pdf_break_properties] break-inside pages={d} (expected 3)\n", .{pages});
        }
        checkCase(
            "e2e_pdf_break_properties",
            *passed,
            *failed,
            "break-inside:avoid moves blocks the heuristic would cut",
            ok,
        );
    }

    std.debug.print("[e2e_pdf_break_properties] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
