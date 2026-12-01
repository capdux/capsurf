import { CdpClient, checkCase, shouldRunCase } from "./batch36_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_html_parser] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "parseHtml: Basic HTML structure")) {
        const set_ok = client.setContent("<html><body><h1>Hello</h1></body></html>");
        const ok = set_ok && client.evalContains("document.querySelector('h1').textContent", "\"Hello\"");
        checkCase("e2e_html_parser", *passed, *failed, "parseHtml: Basic HTML structure", ok);
    }

    if (shouldRunCase(case_filter, "parseHtml: Misnested tags (AAA)")) {
        const set_ok = client.setContent("<div><b>Bold <i>Italic</b> Still Italic?</i></div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const t = document.querySelector('b').textContent;" ++
            "  return t.includes('Bold ') && t.includes('Italic');" ++
            "})()",
        );
        checkCase("e2e_html_parser", *passed, *failed, "parseHtml: Misnested tags (AAA)", ok);
    }

    std.debug.print("[e2e_html_parser] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
