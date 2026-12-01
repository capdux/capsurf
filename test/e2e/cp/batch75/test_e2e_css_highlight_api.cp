import { CdpClient, checkCase, shouldRunCase } from "./batch75_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[e2e_css_highlight_api] launch failed\n", .{});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "Highlight and CSS.highlights behave as setlike and maplike")) {
        const html =
            "<p id=\"p\">hello</p>\n" ++
            "<script>\n" ++
            "  const range = document.createRange();\n" ++
            "  range.selectNodeContents(document.getElementById('p'));\n" ++
            "  const hl = new Highlight(range);\n" ++
            "  CSS.highlights.set('search', hl);\n" ++
            "  let rejected = false;\n" ++
            "  try { CSS.highlights.set('bad', {}); } catch (e) { rejected = e instanceof TypeError; }\n" ++
            "  window.__hl = JSON.stringify({\n" ++
            "    size: hl.size,\n" ++
            "    has: hl.has(range),\n" ++
            "    priority: hl.priority,\n" ++
            "    type: hl.type,\n" ++
            "    same: CSS.highlights.get('search') === hl,\n" ++
            "    registry: CSS.highlights instanceof HighlightRegistry,\n" ++
            "    fromPoint: CSS.highlights.highlightsFromPoint(0, 0).length,\n" ++
            "    rejected,\n" ++
            "  });\n" ++
            "</script>";

        const ok = client.setContent(html) && client.evalTrue(
            "(() => {" ++
            "  const d = JSON.parse(window.__hl);" ++
            "  return d.size === 1 && d.has === true && d.priority === 0 && " ++
            "    d.type === 'highlight' && d.same === true && d.registry === true && " ++
            "    d.fromPoint === 0 && d.rejected === true;" ++
            "})()",
        );
        checkCase(
            "e2e_css_highlight_api",
            *passed,
            *failed,
            "Highlight and CSS.highlights behave as setlike and maplike",
            ok,
        );
    }

    std.debug.print("[e2e_css_highlight_api] summary: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0;
}
