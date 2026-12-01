import { CdpClient, checkCase, shouldRunCase } from "./batch71_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_container_queries] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "container shorthand and size queries use the laid-out container")) {
        const html =
            "<style>" ++
            "  .container { container: probe / inline-size; width: 800px; }" ++
            "  @container probe (width > 730px) {" ++
            "    .target { padding-left: 12rem; color: red; }" ++
            "  }" ++
            "</style>" ++
            "<div class=\"container\"><div class=\"target\">probe</div></div>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const container = document.querySelector('.container');" ++
            "  const target = document.querySelector('.target');" ++
            "  if (!container || !target) return false;" ++
            "  const containerStyle = getComputedStyle(container);" ++
            "  const targetStyle = getComputedStyle(target);" ++
            "  return containerStyle.containerType === 'inline-size'" ++
            "    && containerStyle.containerName === 'probe'" ++
            "    && targetStyle.paddingLeft === '192px'" ++
            "    && targetStyle.color === 'rgb(255, 0, 0)';" ++
            "})()",
        );
        checkCase(
            "e2e_container_queries",
            *passed,
            *failed,
            "container shorthand and size queries use the laid-out container",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a query inside a resized container sees the size the outer query gave it")) {
        const html =
            "<style>" ++
            "  .outer { container-type: inline-size; width: 800px; }" ++
            "  .inner { container-type: inline-size; width: 50%; }" ++
            "  @container (width > 700px) { .inner { width: 25%; } }" ++
            "  @container (width < 300px) { .leaf { padding-left: 7px; color: rgb(0, 128, 0); } }" ++
            "</style>" ++
            "<div class=\"outer\"><div class=\"inner\"><div class=\"leaf\">leaf</div></div></div>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const inner = document.querySelector('.inner');" ++
            "  const leaf = document.querySelector('.leaf');" ++
            "  if (!inner || !leaf) return false;" ++
            "  const leafStyle = getComputedStyle(leaf);" ++
            "  return inner.getBoundingClientRect().width === 200" ++
            "    && leafStyle.paddingLeft === '7px'" ++
            "    && leafStyle.color === 'rgb(0, 128, 0)';" ++
            "})()",
        );
        checkCase(
            "e2e_container_queries",
            *passed,
            *failed,
            "a query inside a resized container sees the size the outer query gave it",
            ok,
        );
    }

    std.debug.print("[e2e_container_queries] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
