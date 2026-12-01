import { CdpClient, checkCase, shouldRunCase } from "./batch42_helpers";

pub fn runSuite(port: u16, user_data_dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc = gpa.allocator();

    let client = CdpClient.launch(alloc, port, user_data_dir) catch return false;
    defer {
        client.close();
        client.deinit();
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "svg_icon_inside_label")) {
        let ok = client.setContent(
            "<!doctype html>" ++
            "<input type=\"checkbox\" id=\"c\">" ++
            "<label for=\"c\" id=\"l\"></label>" ++
            "<script>" ++
            "  const ns = \"http://www.w3.org/2000/svg\";" ++
            "  const svg = document.createElementNS(ns, \"svg\");" ++
            "  svg.id = \"icon\";" ++
            "  svg.setAttribute(\"width\", \"40\");" ++
            "  svg.setAttribute(\"height\", \"40\");" ++
            "  const rect = document.createElementNS(ns, \"rect\");" ++
            "  rect.setAttribute(\"width\", \"40\");" ++
            "  rect.setAttribute(\"height\", \"40\");" ++
            "  rect.setAttribute(\"fill\", \"red\");" ++
            "  svg.appendChild(rect);" ++
            "  document.getElementById(\"l\").appendChild(svg);" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const b = document.getElementById('icon').getBoundingClientRect();" ++
                "  const e = document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2);" ++
                "  return Boolean(e && e.namespaceURI === 'http://www.w3.org/2000/svg');" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.clickSelector("#icon");
        }
        if (ok) {
            ok = client.evalTrue("document.getElementById('c').checked === true");
        }
        checkCase("label_svg_content_activation", *passed, *failed, "svg_icon_inside_label", ok);
    }

    std.debug.print(
        "[label_svg_content_activation] summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
