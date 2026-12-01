import { CdpClient, checkCase, shouldRunCase } from "./batch93_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_vendor_prefix_style] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "prefixed style properties round-trip and reach the cascade")) {
        const res = client.evaluate(
            "(() => {" ++
            "  const el = document.createElement('div');" ++
            "  document.body.appendChild(el);" ++
            "  el.style.setProperty('-webkit-border-radius', '1px');" ++
            "  const prefixedSet = el.style.getPropertyValue('-webkit-border-radius');" ++
            "  el.style.cssText = '';" ++
            "  el.style.setProperty('-webkit-align-content', 'center');" ++
            "  const aliasTarget = el.style.getPropertyValue('align-content');" ++
            "  el.style.cssText = '';" ++
            "  el.style.webkitTransform = 'scale(4)';" ++
            "  const camelWrite = el.style.getPropertyValue('-webkit-transform');" ++
            "  el.style.cssText = 'transform: scale(5)';" ++
            "  const computedAlias = getComputedStyle(el).getPropertyValue('-webkit-transform');" ++
            "  return prefixedSet === '1px'" ++
            "    && aliasTarget === 'center'" ++
            "    && camelWrite === 'scale(4)'" ++
            "    && computedAlias === 'matrix(5, 0, 0, 5, 0, 0)';" ++
            "})()",
        ) catch "";
        defer if (res.len > 0) alloc.free(res);
        const ok = res.len > 0 &&
            std.mem.indexOf(u8, res, "\"exceptionDetails\"") == null &&
            std.mem.indexOf(u8, res, "\"value\":true") != null;
        checkCase(
            "e2e_vendor_prefix_style",
            *passed,
            *failed,
            "prefixed style properties round-trip and reach the cascade",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cssFloat is an alias for float, not its own property")) {
        const res = client.evaluate(
            "(() => {" ++
            "  const box = document.createElement('div');" ++
            "  box.style.cssText = 'float: left; width: 40px; height: 40px';" ++
            "  document.body.appendChild(box);" ++
            "  const aliasRead = box.style.cssFloat;" ++
            "  const plainRead = box.style.float;" ++
            "  const computedRead = getComputedStyle(box).float;" ++
            "  box.style.cssFloat = 'right';" ++
            "  const afterAliasWrite = getComputedStyle(box).float;" ++
            "  const plainSeesIt = box.style.float;" ++
            "  const text = box.style.cssText;" ++
            "  box.style.setProperty('float', 'none');" ++
            "  const afterSetProperty = getComputedStyle(box).float;" ++
            "  return aliasRead === 'left'" ++
            "    && plainRead === 'left'" ++
            "    && computedRead === 'left'" ++
            "    && afterAliasWrite === 'right'" ++
            "    && plainSeesIt === 'right'" ++
            "    && text.indexOf('css-float') < 0" ++
            "    && afterSetProperty === 'none';" ++
            "})()",
        ) catch "";
        defer if (res.len > 0) alloc.free(res);
        const ok = res.len > 0 &&
            std.mem.indexOf(u8, res, "\"exceptionDetails\"") == null &&
            std.mem.indexOf(u8, res, "\"value\":true") != null;
        checkCase(
            "e2e_vendor_prefix_style",
            *passed,
            *failed,
            "cssFloat is an alias for float, not its own property",
            ok,
        );
    }

    std.debug.print("[e2e_vendor_prefix_style] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
