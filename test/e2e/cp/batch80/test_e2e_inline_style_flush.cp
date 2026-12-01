import { CdpClient, checkCase, shouldRunCase } from "./batch80_helpers";

const PAGE_HTML: []const u8 = "<!doctype html><div id='t'>x</div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_style_flush] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case1 = "inline style flush: none colors, shorthand overlap, no-op clears";
    if (shouldRunCase(case_filter, case1)) {
        let ok = client.gotoDataHtmlDomContentLoaded(PAGE_HTML, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const t = document.getElementById('t');" ++
                "  if (!t) return false;" ++
                "  t.style.color = 'rgb(none none none)';" ++
                "  const specifiedNone = t.style.getPropertyValue('color');" ++
                "  const computedNone = getComputedStyle(t).color;" ++
                "  t.style.setProperty('margin', '10px');" ++
                "  t.style.setProperty('margin-left', '5px');" ++
                "  t.style.setProperty('margin', '20px');" ++
                "  const marginLeft = getComputedStyle(t).marginLeft;" ++
                "  t.style.removeProperty('margin-top');" ++
                "  const removedTop = getComputedStyle(t).marginTop;" ++
                "  const survivingRight = getComputedStyle(t).marginRight;" ++
                "  const noneAfterRemoval = getComputedStyle(t).color;" ++
                "  t.style.color = 'rgb(102, 51, 153)';" ++
                "  t.style.backgroundColor = '';" ++
                "  t.style.backgroundColor = 'rgb(from currentColor r g b)';" ++
                "  const currentcolorBg = getComputedStyle(t).backgroundColor;" ++
                "  return specifiedNone === 'rgb(0, 0, 0)' &&" ++
                "    computedNone === 'color(srgb none none none)' &&" ++
                "    marginLeft === '20px' &&" ++
                "    removedTop === '0px' &&" ++
                "    survivingRight === '20px' &&" ++
                "    noneAfterRemoval === 'color(srgb none none none)' &&" ++
                "    currentcolorBg === 'color(srgb 0.4 0.2 0.6)';" ++
                "})()",
            );
        }
        checkCase("e2e_inline_style_flush", *passed, *failed, case1, ok);
    }

    const case2 = "inline style removal expands shorthands and legacy aliases";
    if (shouldRunCase(case_filter, case2)) {
        let ok = client.gotoDataHtmlDomContentLoaded(PAGE_HTML, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const t = document.getElementById('t');" ++
                "  if (!t) return false;" ++
                "  t.style.background = 'none';" ++
                "  const afterBackground = t.style.length;" ++
                "  for (const p of [" ++
                "    'background-image'," ++
                "    'background-position'," ++
                "    'background-size'," ++
                "    'background-repeat'," ++
                "    'background-attachment'," ++
                "    'background-origin'," ++
                "    'background-clip'," ++
                "    'background-color'," ++
                "  ]) {" ++
                "    t.style.setProperty(p, '');" ++
                "  }" ++
                "  const afterLonghandClears = t.style.length;" ++
                "  const backgroundRead = t.style.getPropertyValue('background');" ++
                "  const attrAfterClears = t.getAttribute('style') ?? '';" ++
                "  t.style.gap = '10px 20%';" ++
                "  const afterGap = t.style.length;" ++
                "  t.style.setProperty('grid-row-gap', '');" ++
                "  const afterRowAlias = t.style.length;" ++
                "  const columnGapSurvives = t.style.getPropertyValue('column-gap');" ++
                "  t.style.setProperty('grid-column-gap', '');" ++
                "  const afterColumnAlias = t.style.length;" ++
                "  t.style.margin = '1px 2px';" ++
                "  const afterMargin = t.style.length;" ++
                "  t.style.removeProperty('margin');" ++
                "  const afterMarginRemove = t.style.length;" ++
                "  const marginTop = t.style.marginTop;" ++
                "  return afterBackground > 0 &&" ++
                "    afterLonghandClears === 0 &&" ++
                "    backgroundRead === '' &&" ++
                "    attrAfterClears === '' &&" ++
                "    afterGap === 2 &&" ++
                "    afterRowAlias === 1 &&" ++
                "    columnGapSurvives === '20%' &&" ++
                "    afterColumnAlias === 0 &&" ++
                "    afterMargin === 4 &&" ++
                "    afterMarginRemove === 0 &&" ++
                "    marginTop === '';" ++
                "})()",
            );
        }
        checkCase("e2e_inline_style_flush", *passed, *failed, case2, ok);
    }

    std.debug.print("[e2e_inline_style_flush] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
