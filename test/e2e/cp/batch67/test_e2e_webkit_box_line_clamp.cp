import { CdpClient, checkCase, shouldRunCase } from "./batch67_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_webkit_box_line_clamp] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "webkit-box computes, adjusts, clamps and lays out per axis")) {
        const res = client.evaluate(
            "(() => {" ++
            "  document.body.innerHTML = `" ++
            "    <div id=plain style=\"display:-webkit-box\">x</div>" ++
            "    <div id=clamped style=\"width:200px;font:16px/20px sans-serif;display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2;overflow:hidden\">" ++
            "      one two three four five six seven eight nine ten eleven twelve thirteen fourteen</div>" ++
            "    <div id=unclamped style=\"width:200px;font:16px/20px sans-serif\">" ++
            "      one two three four five six seven eight nine ten eleven twelve thirteen fourteen</div>" ++
            "    <div id=horiz style=\"display:-webkit-box;-webkit-box-orient:horizontal;-webkit-line-clamp:2\">x</div>" ++
            "    <div id=row style=\"display:-webkit-box\"><div style=\"width:50px;height:20px\"></div><div style=\"width:50px;height:20px\"></div></div>" ++
            "    <div id=col style=\"display:-webkit-box;-webkit-box-orient:vertical\"><div style=\"width:50px;height:20px\"></div><div style=\"width:50px;height:20px\"></div></div>`;" ++
            "  const cs = (id) => getComputedStyle(document.getElementById(id));" ++
            "  const h = (id) => document.getElementById(id).getBoundingClientRect().height;" ++
            "  const r = {" ++
            "    plainDisplay: cs('plain').display," ++
            "    clampedDisplay: cs('clamped').display," ++
            "    horizDisplay: cs('horiz').display," ++
            "    clampValue: cs('clamped').getPropertyValue('-webkit-line-clamp')," ++
            "    clampedToTwoLines: h('clamped') <= 45," ++
            "    unclampedTaller: h('unclamped') >= h('clamped') + 20," ++
            "    rowH: h('row')," ++
            "    colH: h('col')," ++
            "  };" ++
            "  return JSON.stringify(r);" ++
            "})()",
        ) catch "";
        defer if (res.len > 0) alloc.free(res);

        const ok = res.len > 0 &&
            std.mem.indexOf(u8, res, "\"exceptionDetails\"") == null &&
            std.mem.indexOf(u8, res, "\\\"plainDisplay\\\":\\\"-webkit-box\\\"") != null &&
            std.mem.indexOf(u8, res, "\\\"clampedDisplay\\\":\\\"flow-root\\\"") != null &&
            std.mem.indexOf(u8, res, "\\\"horizDisplay\\\":\\\"-webkit-box\\\"") != null &&
            std.mem.indexOf(u8, res, "\\\"clampValue\\\":\\\"2\\\"") != null &&
            std.mem.indexOf(u8, res, "\\\"clampedToTwoLines\\\":true") != null &&
            std.mem.indexOf(u8, res, "\\\"unclampedTaller\\\":true") != null &&
            std.mem.indexOf(u8, res, "\\\"rowH\\\":20") != null &&
            std.mem.indexOf(u8, res, "\\\"colH\\\":40") != null;

        checkCase(
            "e2e_webkit_box_line_clamp",
            *passed,
            *failed,
            "webkit-box computes, adjusts, clamps and lays out per axis",
            ok,
        );
    }

    std.debug.print("[e2e_webkit_box_line_clamp] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
