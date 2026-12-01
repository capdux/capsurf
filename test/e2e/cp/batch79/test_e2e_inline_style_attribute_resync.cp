import { CdpClient, checkCase, shouldRunCase } from "./batch79_helpers";

const MARKUP: []const u8 =
    "<div id=\"t\">x</div>\n" ++
    "<script>\n" ++
    "  const el = document.getElementById(\"t\");\n" ++
    "  const cs = (p) => getComputedStyle(el)[p];\n" ++
    "  const out = {};\n" ++
    "\n" ++
    "  // 1. String setter drops the scratch: cssText and reads follow the attribute.\n" ++
    "  el.style[\"transition-delay\"] = \"1ms\";\n" ++
    "  el.style = \"\";\n" ++
    "  out.cssTextAfterStringSetter = el.style.cssText;\n" ++
    "  out.attrAfterStringSetter = el.getAttribute(\"style\");\n" ++
    "  // A property write after the reset must not bring transition-delay back.\n" ++
    "  el.style.rotate = \"1deg\";\n" ++
    "  out.attrAfterWrite = el.getAttribute(\"style\");\n" ++
    "  out.rotateAfterWrite = cs(\"rotate\");\n" ++
    "  el.style.rotate = \"hypot(1grad)\";\n" ++
    "  out.rotateAfterSecondWrite = cs(\"rotate\");\n" ++
    "\n" ++
    "  // 2. setAttribute(\"style\", ...) replaces the block; reads see the new text.\n" ++
    "  el.setAttribute(\"style\", \"color: rgb(1, 2, 3); margin-left: 7px\");\n" ++
    "  out.colorAfterSetAttribute = el.style.color;\n" ++
    "  out.marginAfterSetAttribute = el.style.marginLeft;\n" ++
    "  out.rotateAfterSetAttribute = el.style.rotate;\n" ++
    "  el.style.marginLeft = \"9px\";\n" ++
    "  out.attrAfterSetAttributeWrite = el.getAttribute(\"style\");\n" ++
    "\n" ++
    "  // 3. removeAttribute(\"style\") empties the block; an invalid value written\n" ++
    "  //    next has nothing stale to fall back to.\n" ++
    "  el.style.zIndex = \"11\";\n" ++
    "  el.removeAttribute(\"style\");\n" ++
    "  out.lengthAfterRemove = el.style.length;\n" ++
    "  el.style.setProperty(\"z-index\", \"1e1\");\n" ++
    "  out.zIndexAfterInvalidWrite = cs(\"z-index\");\n" ++
    "  out.attrAfterInvalidWrite = el.getAttribute(\"style\");\n" ++
    "\n" ++
    "  window.__out = out;\n" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_style_attribute_resync] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "inline-style-proxy-follows-the-style-content-attribute")) {
        const set_ok = client.setContent(MARKUP);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = window.__out;" ++
            "  if (!r) return false;" ++
            "  const setAttr = r.attrAfterSetAttributeWrite || '';" ++
            "  const invalidAttr = r.attrAfterInvalidWrite ?? '';" ++
            "  return r.cssTextAfterStringSetter === ''" ++
            "    && r.attrAfterStringSetter === ''" ++
            "    && r.attrAfterWrite === 'rotate: 1deg;'" ++
            "    && r.rotateAfterWrite === '1deg'" ++
            "    && r.rotateAfterSecondWrite === '0.9deg'" ++
            "    && r.colorAfterSetAttribute === 'rgb(1, 2, 3)'" ++
            "    && r.marginAfterSetAttribute === '7px'" ++
            "    && r.rotateAfterSetAttribute === ''" ++
            "    && setAttr.indexOf('rotate') === -1" ++
            "    && setAttr.indexOf('margin-left: 9px') !== -1" ++
            "    && setAttr.indexOf('color: rgb(1, 2, 3)') !== -1" ++
            "    && r.lengthAfterRemove === 0" ++
            "    && r.zIndexAfterInvalidWrite === 'auto'" ++
            "    && invalidAttr.indexOf('z-index') === -1;" ++
            "})()",
        );
        checkCase(
            "e2e_inline_style_attribute_resync",
            *passed,
            *failed,
            "inline-style-proxy-follows-the-style-content-attribute",
            ok,
        );
    }

    std.debug.print("[e2e_inline_style_attribute_resync] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
