import { CdpClient, checkCase, shouldRunCase } from "./batch91_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_table_anonymous_boxes] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "misparented-table-boxes-get-anonymous-wrappers")) {
        const html =
            "<style>\n" ++
            "  body { margin: 0; font: 16px/1 monospace; }\n" ++
            "  .cell { display: table-cell; width: 60px; height: 20px; }\n" ++
            "  #wrap { width: 300px; }\n" ++
            "  #centered { display: table; margin: 0 auto; }\n" ++
            "  #inner { width: 120px; height: 40px; background: #cfc; }\n" ++
            "  #mixed { display: table; }\n" ++
            "  #mixed .r { display: table-row; }\n" ++
            "  #mixed .c { display: table-cell; width: 50px; height: 20px; }\n" ++
            "</style>\n" ++
            "<div id=\"wrap\">\n" ++
            "  <span id=\"a\" class=\"cell\">a</span>\n" ++
            "  <span id=\"b\" class=\"cell\">b</span>\n" ++
            "  <span id=\"c\" class=\"cell\">c</span>\n" ++
            "</div>\n" ++
            "<div id=\"centered\"><div id=\"inner\">centered</div></div>\n" ++
            "<div id=\"mixed\">\n" ++
            "  <div id=\"stray1\" class=\"c\">s1</div>\n" ++
            "  <div id=\"stray2\" class=\"c\">s2</div>\n" ++
            "  <div class=\"r\"><div id=\"r1c1\" class=\"c\">x</div><div id=\"r1c2\" class=\"c\">y</div></div>\n" ++
            "</div>";

        const ok = client.setViewport(500, 400) &&
            client.setContent(html) &&
            client.evalTrue(
                "(() => {" ++
                "  const r = (id) => {" ++
                "    const b = document.getElementById(id).getBoundingClientRect();" ++
                "    return { x: Math.round(b.x), y: Math.round(b.y), w: Math.round(b.width), h: Math.round(b.height) };" ++
                "  };" ++
                "  const a = r('a'), b = r('b'), c = r('c');" ++
                "  const inner = r('inner'), centered = r('centered');" ++
                "  const s1 = r('stray1'), s2 = r('stray2'), r1c1 = r('r1c1');" ++
                "  return a.y === b.y && b.y === c.y" ++
                "    && a.x < b.x && b.x < c.x" ++
                "    && inner.w === 120 && inner.h === 40" ++
                "    && centered.x === 190" ++
                "    && s1.y === s2.y && s1.x < s2.x" ++
                "    && r1c1.y > s1.y;" ++
                "})()",
            );

        checkCase(
            "e2e_table_anonymous_boxes",
            *passed,
            *failed,
            "misparented-table-boxes-get-anonymous-wrappers",
            ok,
        );
    }

    std.debug.print("[e2e_table_anonymous_boxes] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
