import { CdpClient, checkCase, shouldRunCase } from "./batch16_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_animated_string] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "svg-animated-string-interface-not-constructor")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var out = { type: typeof SVGAnimatedString, ctor: null, base: null, anim: null };" ++
            "    try {" ++
            "      new SVGAnimatedString();" ++
            "      out.ctor = 'ok';" ++
            "    } catch (e) {" ++
            "      out.ctor = e.name;" ++
            "    }" ++
            "    var base = Object.getOwnPropertyDescriptor(SVGAnimatedString.prototype, 'baseVal');" ++
            "    var anim = Object.getOwnPropertyDescriptor(SVGAnimatedString.prototype, 'animVal');" ++
            "    out.base = base && typeof base.get === 'function'" ++
            "      ? (typeof base.set === 'function' ? 'get/set' : 'get')" ++
            "      : 'none';" ++
            "    out.anim = anim && typeof anim.get === 'function'" ++
            "      ? (typeof anim.set === 'function' ? 'get/set' : 'get')" ++
            "      : 'none';" ++
            "    globalThis.__svgStringReport = JSON.stringify(out);" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const out = JSON.parse(globalThis.__svgStringReport || '{}');" ++
            "  return out.type === 'function'" ++
            "    && out.ctor === 'TypeError'" ++
            "    && out.base === 'get/set'" ++
            "    && out.anim === 'get';" ++
            "})()",
        );
        checkCase(
            "e2e_svg_animated_string",
            *passed,
            *failed,
            "svg-animated-string-interface-not-constructor",
            ok,
        );
    }

    std.debug.print("[e2e_svg_animated_string] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
