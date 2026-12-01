import { CdpClient, checkCase, shouldRunCase } from "./batch12_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_title_svg] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: an inline svg's <title> never names the document
    if (shouldRunCase(case_filter, "inline-svg-title-never-names-document")) {
        const set_ok = client.setContent(
            "<!doctype html><head><title>Real title</title></head><body>" ++
            "<div id=\"box\"></div><svg><title>Icon</title></svg>" ++
            "<script>document.getElementById('box').appendChild(document.querySelector('head > title'));</script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  if (document.title !== 'Real title') return false;" ++
            "  document.title = 'Renamed';" ++
            "  const svgTitle = document.querySelector('svg title');" ++
            "  return document.title === 'Renamed' && svgTitle && svgTitle.textContent === 'Icon';" ++
            "})()",
        );
        checkCase(
            "e2e_document_title_svg",
            *passed,
            *failed,
            "inline-svg-title-never-names-document",
            ok1,
        );
    }

    // Case 2: a standalone svg document takes its title from the root svg
    if (shouldRunCase(case_filter, "standalone-svg-document-title")) {
        const nav_ok = client.navigate(
            "data:image/svg+xml;charset=utf-8,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2210%22%20height%3D%2210%22%3E%3Ctitle%3ELogo%3C%2Ftitle%3E%3Crect%20width%3D%2210%22%20height%3D%2210%22%2F%3E%3C%2Fsvg%3E",
        );
        const ok2 = nav_ok && client.evalTrue(
            "(() => {" ++
            "  if (document.title !== 'Logo') return false;" ++
            "  const parsed = new DOMParser().parseFromString(" ++
            "    '<svg xmlns=\"http://www.w3.org/2000/svg\"><title>Parsed</title></svg>'," ++
            "    'image/svg+xml'" ++
            "  );" ++
            "  return parsed.title === 'Parsed';" ++
            "})()",
        );
        checkCase(
            "e2e_document_title_svg",
            *passed,
            *failed,
            "standalone-svg-document-title",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_document_title_svg] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
