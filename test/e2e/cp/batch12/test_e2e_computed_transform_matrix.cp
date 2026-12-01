import { CdpClient, checkCase, shouldRunCase } from "./batch12_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_computed_transform_matrix] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: transform reads back as the matrix Chrome prints
    if (shouldRunCase(case_filter, "transform-reads-back-chrome-matrix")) {
        const set_ok = client.setContent("<div id=\"host\"></div>");
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const cases = {" ++
            "    r30: 'rotate(30deg)'," ++
            "    r90: 'rotate(90deg)'," ++
            "    r180: 'rotate(180deg)'," ++
            "    r0: 'rotate(0deg)'," ++
            "    big: 'scale(1234567.5)'," ++
            "    pct: 'translateX(50%) translateY(10%)'," ++
            "    skew: 'skewX(10deg)'," ++
            "    td: 'translateZ(10px)'," ++
            "    rx: 'rotateX(45deg)'," ++
            "    rx360: 'rotateX(360deg)'," ++
            "    rx720: 'rotateX(720deg)'," ++
            "    axis360: 'rotate3d(1, 1, 0, 360deg)'," ++
            "    rx180: 'rotateX(180deg)'," ++
            "    none: 'none'," ++
            "    tiny: 'matrix(0.0000123456, 0, 0, 1, 0, 0)'," ++
            "    neg0: 'matrix(-0, 0, 0, 1, 0, 0)'," ++
            "  };" ++
            "  const expected = {" ++
            "    r30: 'matrix(0.866025, 0.5, -0.5, 0.866025, 0, 0)'," ++
            "    r90: 'matrix(0, 1, -1, 0, 0, 0)'," ++
            "    r180: 'matrix(-1, 0, 0, -1, 0, 0)'," ++
            "    r0: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    big: 'matrix(1.23457e+06, 0, 0, 1.23457e+06, 0, 0)'," ++
            "    pct: 'matrix(1, 0, 0, 1, 100, 10)'," ++
            "    skew: 'matrix(1, 0, 0.176327, 1, 0, 0)'," ++
            "    td: 'matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 10, 1)'," ++
            "    rx: 'matrix3d(1, 0, 0, 0, 0, 0.707107, 0.707107, 0, 0, -0.707107, 0.707107, 0, 0, 0, 0, 1)'," ++
            "    rx360: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    rx720: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    axis360: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    rx180: 'matrix3d(1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1)'," ++
            "    none: 'none'," ++
            "    tiny: 'matrix(1.23456e-05, 0, 0, 1, 0, 0)'," ++
            "    neg0: 'matrix(0, 0, 0, 1, 0, 0)'," ++
            "    displayNone: 'none'," ++
            "  };" ++
            "  const out = {};" ++
            "  for (const [key, transform] of Object.entries(cases)) {" ++
            "    const el = document.createElement('div');" ++
            "    el.style.cssText = 'width:200px;height:100px;transform:' + transform;" ++
            "    document.body.appendChild(el);" ++
            "    out[key] = getComputedStyle(el).transform;" ++
            "    el.remove();" ++
            "  }" ++
            "  const hidden = document.createElement('div');" ++
            "  hidden.style.cssText = 'display:none;transform:translateX(50%) rotate(30deg)';" ++
            "  document.body.appendChild(hidden);" ++
            "  out.displayNone = getComputedStyle(hidden).transform;" ++
            "  for (const k of Object.keys(expected)) {" ++
            "    if (out[k] !== expected[k]) return false;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
        checkCase(
            "e2e_computed_transform_matrix",
            *passed,
            *failed,
            "transform-reads-back-chrome-matrix",
            ok1,
        );
    }

    // Case 2: an animated rotation reads back as Chrome's matrix
    if (shouldRunCase(case_filter, "animated-rotation-reads-back-matrix")) {
        const set_ok = client.setContent("<div id=\"t\">x</div>");
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const a = el.animate({" ++
            "    color: ['#205080', '#d0a040']," ++
            "    transform: ['rotate(0deg)', 'rotate(143deg)']," ++
            "    easing: 'cubic-bezier(0.3,0.15,0.55,0.85)'," ++
            "  }, 3000);" ++
            "  a.pause();" ++
            "  a.currentTime = 1370;" ++
            "  const cs = getComputedStyle(el);" ++
            "  return (cs.color + cs.transform) === 'rgb(123, 121, 95)matrix(0.275583, 0.961277, -0.961277, 0.275583, 0, 0)';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_transform_matrix",
            *passed,
            *failed,
            "animated-rotation-reads-back-matrix",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_computed_transform_matrix] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
