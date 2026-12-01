import { CdpClient, checkCase, shouldRunCase } from "./batch34_helpers";

const HTML_CASE1: []const u8 =
    "<style>" ++
    "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
    "  .outer { width: 160px; height: 220px; display: flex; justify-content: center; }" ++
    "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
    "  .legend { display: flex; flex: 1 1 0%; justify-content: center; height: 200px; }" ++
    "  .chart { flex: 1 1 0%; min-width: 0; position: relative; }" ++
    "  svg { width: 100%; height: 104px; display: block; }" ++
    "</style>" ++
    "<div class=\"outer\">" ++
    "  <figure><div class=\"legend\"><div class=\"chart\"><svg viewBox=\"0 0 165 104\"></svg></div></div></figure>" ++
    "  <figure><div class=\"legend\"><div class=\"chart\"><svg viewBox=\"0 0 155 104\"></svg></div></div></figure>" ++
    "</div>";

const HTML_CASE2: []const u8 =
    "<style>" ++
    "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
    "  .outer { width: 160px; height: 220px; display: flex; justify-content: center; }" ++
    "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
    "  .legend { display: flex; flex-direction: column; flex-wrap: wrap; gap: 8px 16px; flex: 1 1 0%; justify-content: space-between; height: 200px; }" ++
    "  .item { display: flex; flex-direction: column; flex: 0 1 auto; }" ++
    "  .label { display: flex; }" ++
    "  .marker { width: 10.5px; height: 10.5px; }" ++
    "  .chart { flex: 1 1 0%; position: relative; overflow: hidden; }" ++
    "  .abs { position: absolute; }" ++
    "  .auto { width: 100%; height: 100%; min-width: 0; aspect-ratio: 165 / 102; overflow: hidden; }" ++
    "  .auto > div { width: 165px; height: 102px; overflow: hidden; }" ++
    "  svg { display: block; }" ++
    "</style>" ++
    "<div class=\"outer\">" ++
    "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 165 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
    "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 155 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
    "</div>";

const HTML_CASE3: []const u8 =
    "<style>" ++
    "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
    "  .section { width: 160px; height: 229px; display: flex; gap: 16px; }" ++
    "  hr { width: 1px; height: 100%; }" ++
    "  .row { width: 100%; display: flex; justify-content: center; }" ++
    "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
    "  .legend { display: flex; flex-direction: column; flex-wrap: wrap; gap: 8px 16px; flex: 1 1 0%; justify-content: space-between; min-height: 100%; }" ++
    "  .item { display: flex; flex-direction: column; flex: 0 1 auto; }" ++
    "  .label { display: flex; align-items: center; font-size: 14px; }" ++
    "  .marker { display: block; width: 10.5px; height: 10.5px; min-height: 10.5px; margin-right: 6px; }" ++
    "  .value { font-size: 20px; }" ++
    "  .chart { flex: 1 1 0%; position: relative; overflow: hidden; }" ++
    "  .abs { position: absolute; }" ++
    "  .auto { width: 100%; height: 100%; min-width: 0; aspect-ratio: 165 / 102; overflow: hidden; }" ++
    "  .auto > div { width: 165px; height: 102px; overflow: hidden; }" ++
    "  svg { max-width: 100%; }" ++
    "</style>" ++
    "<div class=\"section\"><hr><div class=\"row\">" ++
    "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 165 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
    "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 155 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
    "</div></div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_flex_svg_intrinsic] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "flex figures shrink below viewBox-only SVG content")) {
        let ok = false;
        if (client.setContent(HTML_CASE1)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const res = [...document.querySelectorAll('figure')].map((element) => {" ++
                "    const rect = element.getBoundingClientRect();" ++
                "    return { x: rect.x, width: rect.width };" ++
                "  });" ++
                "  return JSON.stringify(res) === JSON.stringify([{ x: 0, width: 80 }, { x: 80, width: 80 }]);" ++
                "})()",
            );
        }
        checkCase(
            "e2e_flex_svg_intrinsic",
            *passed,
            *failed,
            "flex figures shrink below viewBox-only SVG content",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "ratio wrappers do not inflate flex legends")) {
        let ok = false;
        if (client.setContent(HTML_CASE2)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const figures = [...document.querySelectorAll('figure')].map((element) => {" ++
                "    const rect = element.getBoundingClientRect();" ++
                "    return { width: rect.width };" ++
                "  });" ++
                "  return figures.length === 2 && figures.every(({ width }) => width > 60 && width < 100);" ++
                "})()",
            );
        }
        checkCase(
            "e2e_flex_svg_intrinsic",
            *passed,
            *failed,
            "ratio wrappers do not inflate flex legends",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "nested centered flex rows keep ratio chart legends bounded")) {
        let ok = false;
        if (client.setContent(HTML_CASE3)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const figures = [...document.querySelectorAll('figure')].map((element) => {" ++
                "    const rect = element.getBoundingClientRect();" ++
                "    return { width: rect.width };" ++
                "  });" ++
                "  return figures.length === 2 && figures.every(({ width }) => width > 60 && width < 100);" ++
                "})()",
            );
        }
        checkCase(
            "e2e_flex_svg_intrinsic",
            *passed,
            *failed,
            "nested centered flex rows keep ratio chart legends bounded",
            ok,
        );
    }

    std.debug.print("[e2e_flex_svg_intrinsic] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
