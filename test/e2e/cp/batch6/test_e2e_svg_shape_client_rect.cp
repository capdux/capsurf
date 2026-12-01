import { CdpClient, checkCase, shouldRunCase } from "./batch6_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_shape_client_rect] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: svg shapes report their bbox and scrollIntoView lands on it
    if (shouldRunCase(case_filter, "svg-shape-client-rect")) {
        let ok1 = false;
        const html =
            "<!doctype html>" ++
            "<style>body { margin: 8px }</style>" ++
            "<svg width=\"8000\" height=\"8000\">" ++
            "  <rect width=\"100\" height=\"100\" fill=\"blue\" y=\"1950\" id=\"geometry\"/>" ++
            "  <rect width=\"100\" height=\"100\" fill=\"blue\" transform=\"translate(0, 2950)\" id=\"translated\"/>" ++
            "  <g transform=\"translate(300, 400)\"><circle cx=\"50\" cy=\"50\" r=\"40\"/></g>" ++
            "</svg>";
        if (client.setViewport(800, 600) && client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const rect = (el) => {" ++
                "    const b = el.getBoundingClientRect();" ++
                "    return { x: b.x, y: b.y, w: b.width, h: b.height };" ++
                "  };" ++
                "  const geometry = rect(document.getElementById('geometry'));" ++
                "  const translated = rect(document.getElementById('translated'));" ++
                "  const circle = rect(document.querySelector('circle'));" ++
                "  const group = rect(document.querySelector('g'));" ++
                "  window.scrollTo(0, 0);" ++
                "  document.getElementById('translated').scrollIntoView({ block: 'start', inline: 'start' });" ++
                "  const scrolled = { x: window.scrollX, y: window.scrollY };" ++
                "  const after = rect(document.getElementById('translated'));" ++
                "  const eq = (a, b) => a.x === b.x && a.y === b.y && a.w === b.w && a.h === b.h;" ++
                "  return eq(geometry, { x: 8, y: 1958, w: 100, h: 100 })" ++
                "    && eq(translated, { x: 8, y: 2958, w: 100, h: 100 })" ++
                "    && eq(circle, { x: 318, y: 418, w: 80, h: 80 })" ++
                "    && eq(group, circle)" ++
                "    && scrolled.x === 8 && scrolled.y === 2958" ++
                "    && Math.abs(after.x) < 0.001 && Math.abs(after.y) < 0.001;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_svg_shape_client_rect",
            *passed,
            *failed,
            "svg-shape-client-rect",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_svg_shape_client_rect] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
