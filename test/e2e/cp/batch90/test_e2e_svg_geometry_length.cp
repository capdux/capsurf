import { CdpClient, checkCase, shouldRunCase } from "./batch90_helpers";

const PAGE: []const u8 =
    "<!doctype html><html><body><svg width=\"200\" height=\"200\">\n" ++
    "  <circle id=\"circle\" cx=\"50\" cy=\"50\" r=\"20\"></circle>\n" ++
    "  <ellipse id=\"ellipse\" cx=\"50\" cy=\"50\" rx=\"30\" ry=\"30\"></ellipse>\n" ++
    "  <line id=\"line\" x1=\"0\" y1=\"0\" x2=\"3\" y2=\"4\"></line>\n" ++
    "  <rect id=\"rect\" x=\"0\" y=\"0\" width=\"10\" height=\"20\"></rect>\n" ++
    "  <polyline id=\"polyline\" points=\"0,0 3,4 3,10\"></polyline>\n" ++
    "  <polygon id=\"polygon\" points=\"0,0 3,0 3,4\"></polygon>\n" ++
    "  <path id=\"path\" d=\"M0 0 L10 0\"></path>\n" ++
    "</svg></body></html>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_geometry_length] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "getTotalLength measures the basic SVG shapes";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.gotoDataHtmlDomContentLoaded(PAGE, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const of = (id) => document.querySelector('#' + id).getTotalLength();" ++
                "  const closeTo = (a, b) => Math.abs(a - b) < 0.5e-6;" ++
                "  let htmlThrows = false;" ++
                "  try { document.body.getTotalLength(); } catch { htmlThrows = true; }" ++
                "  return closeTo(of('circle'), 2 * Math.PI * 20) &&" ++
                "    closeTo(of('ellipse'), 2 * Math.PI * 30) &&" ++
                "    closeTo(of('line'), 5) &&" ++
                "    closeTo(of('rect'), 60) &&" ++
                "    closeTo(of('polyline'), 11) &&" ++
                "    closeTo(of('polygon'), 12) &&" ++
                "    of('path') === 0 &&" ++
                "    htmlThrows === true;" ++
                "})()",
            );
        }
        checkCase("e2e_svg_geometry_length", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_svg_geometry_length] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
