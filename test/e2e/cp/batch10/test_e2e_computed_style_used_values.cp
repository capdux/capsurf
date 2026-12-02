import { CdpClient, checkCase, shouldRunCase } from "./batch10_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_computed_style_used_values] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: percentage/calc margin and padding resolve to used px values
    if (shouldRunCase(case_filter, "percentage-calc-margin-padding-px")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"target\" style=\"width:0px;font-size:40px;margin-right:20%;padding-left:calc(10% + 40px)\"></div>" ++
            "</div>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.marginRight === '40px' && s.paddingLeft === '60px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "percentage-calc-margin-padding-px",
            ok1,
        );
    }

    // Case 2: explicit length margin survives over-constrained box unchanged
    if (shouldRunCase(case_filter, "explicit-length-margin-overconstrained")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"target\" style=\"width:0px;margin-left:0px;margin-right:20px\"></div>" ++
            "</div>",
        );
        const ok2 = set_ok && client.evalStr(
            "getComputedStyle(document.getElementById('target')).marginRight",
            "20px",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "explicit-length-margin-overconstrained",
            ok2,
        );
    }

    // Case 3: width/height auto and min-content resolve to used size
    if (shouldRunCase(case_filter, "width-auto-and-min-content")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"target\" style=\"width:0px;height:0px\">" ++
            "    <div id=\"child\" style=\"width:60px;height:80px\"></div>" ++
            "  </div>" ++
            "</div>",
        );
        const ok3 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  target.style.width = 'auto';" ++
            "  const inlineAuto = getComputedStyle(target).width;" ++
            "  target.style.width = 'min-content';" ++
            "  const minContent = getComputedStyle(target).width;" ++
            "  return inlineAuto === '200px' && minContent === '60px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "width-auto-and-min-content",
            ok3,
        );
    }

    // Case 4: Typed OM keeps computed width while CSSOM exposes used value
    if (shouldRunCase(case_filter, "typed-om-vs-cssom-width")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\"><div id=\"target\" style=\"width:25%\"></div></div>",
        );
        const ok4 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  const typed = target.computedStyleMap().get('width');" ++
            "  return getComputedStyle(target).width === '50px' && typed.value === 25 && typed.unit === 'percent';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "typed-om-vs-cssom-width",
            ok4,
        );
    }

    // Case 5: used width respects border-box sizing and min/max constraints
    if (shouldRunCase(case_filter, "border-box-and-max-width")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"border-box\" style=\"box-sizing:border-box;width:50%;padding:10px;border:5px solid\"></div>" ++
            "  <div id=\"clamped\" style=\"width:200px;max-width:100px\"></div>" ++
            "</div>",
        );
        const ok5 = set_ok && client.evalTrue(
            "(() => {" ++
            "  return getComputedStyle(document.getElementById('border-box')).width === '100px'" ++
            "    && getComputedStyle(document.getElementById('clamped')).width === '100px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "border-box-and-max-width",
            ok5,
        );
    }

    // Case 6: non-replaced inline properties do not read zeroed layout fields
    if (shouldRunCase(case_filter, "non-replaced-inline-properties")) {
        const set_ok = client.setContent(
            "<div style=\"width:200px\"><span id=\"target\" style=\"width:50%;margin-left:10%\">x</span></div>",
        );
        const ok6 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.width === '50%' && s.marginLeft === '10%';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "non-replaced-inline-properties",
            ok6,
        );
    }

    // Case 7: min-width/min-height auto resolves to 0px outside flex/grid
    if (shouldRunCase(case_filter, "min-size-auto-outside-flex-grid")) {
        const set_ok = client.setContent(
            "<div id=\"target\" style=\"min-width:auto;min-height:auto\"></div>",
        );
        const ok7 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.minWidth === '0px' && s.minHeight === '0px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "min-size-auto-outside-flex-grid",
            ok7,
        );
    }

    // Case 8: sticky insets resolve against the correct per-axis scrollport
    if (shouldRunCase(case_filter, "sticky-insets-per-axis-scrollport")) {
        const set_ok = client.setContent(
            "<div style=\"overflow:hidden;width:200px;height:150px\">" ++
            "  <div style=\"overflow:hidden clip;width:120px;height:80px\">" ++
            "    <div id=\"target\" style=\"position:sticky;inset:50% calc(20% + 5px) calc(20% + 5px) 60%\"></div>" ++
            "  </div>" ++
            "</div>",
        );
        const ok8 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.top === '75px' && s.right === '29px' && s.bottom === '35px' && s.left === '72px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "sticky-insets-per-axis-scrollport",
            ok8,
        );
    }

    // Case 9: computed style resolves layout-backed length percentages
    if (shouldRunCase(case_filter, "layout-backed-length-percentages")) {
        const set_ok = client.setContent(
            "<div id=\"container\" style=\"width: 400px\">" ++
            "  <div id=\"target\" style=\"margin-left: min(20px, 10%); width: calc(60% - 20px)\"></div>" ++
            "</div>" ++
            "<div style=\"width: 200px\">" ++
            "  <div id=\"auto-block\"></div>" ++
            "  <span id=\"inline\" style=\"width: calc(50% - 10px)\"></span>" ++
            "  <p><span id=\"inline-margin\" style=\"margin-left: 17px\">inline</span>" ++
            "  <span id=\"inline-block-margin\" style=\"display: inline-block; margin-left: 19px\">inline-block</span></p>" ++
            "  <p><img id=\"float-margin\" style=\"float: right; margin-left: 23px\">float text</p>" ++
            "</div>" ++
            "<div style=\"display: table\">" ++
            "  <div id=\"table-row\" style=\"display: table-row; margin-left: min(20px, 10%)\"></div>" ++
            "</div>" ++
            "<div id=\"border-box\" style=\"box-sizing: border-box; width: 100px; padding: 10px; border: 5px solid\"></div>" ++
            "<div id=\"subpixel\" style=\"width: 161.25px\"></div>" ++
            "<div id=\"constrained\" style=\"width: 200px; max-width: 100px\"></div>" ++
            "<div id=\"contents\" style=\"display: contents; width: auto\"></div>" ++
            "<div id=\"hidden\" style=\"display: none; margin-left: min(20px, 10%); width: calc(60% - 20px)\"></div>",
        );
        const ok9 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const container = document.getElementById('container');" ++
            "  const target = document.getElementById('target');" ++
            "  const autoBlock = document.getElementById('auto-block');" ++
            "  const inline = document.getElementById('inline');" ++
            "  const inlineMargin = document.getElementById('inline-margin');" ++
            "  const inlineBlockMargin = document.getElementById('inline-block-margin');" ++
            "  const floatMargin = document.getElementById('float-margin');" ++
            "  const tableRow = document.getElementById('table-row');" ++
            "  const borderBox = document.getElementById('border-box');" ++
            "  const subpixel = document.getElementById('subpixel');" ++
            "  const constrained = document.getElementById('constrained');" ++
            "  const contents = document.getElementById('contents');" ++
            "  const hidden = document.getElementById('hidden');" ++
            "  const before = getComputedStyle(target);" ++
            "  const initMargin = before.marginLeft;" ++
            "  const initWidth = before.width;" ++
            "  container.style.width = '100px';" ++
            "  const after = getComputedStyle(target);" ++
            "  const afterMargin = after.marginLeft;" ++
            "  const afterWidth = after.width;" ++
            "  const hiddenStyle = getComputedStyle(hidden);" ++
            "  const typedAuto = autoBlock.computedStyleMap().get('width').toString();" ++
            "  target.style.width = '25%';" ++
            "  const typedPct = target.computedStyleMap().get('width').toString();" ++
            "  const ok = initMargin === '20px' && initWidth === '220px'" ++
            "    && afterMargin === '10px' && afterWidth === '40px'" ++
            "    && getComputedStyle(autoBlock).width === '200px'" ++
            "    && getComputedStyle(inline).width === 'calc(50% - 10px)'" ++
            "    && getComputedStyle(inlineMargin).marginLeft === '17px'" ++
            "    && getComputedStyle(inlineBlockMargin).marginLeft === '19px'" ++
            "    && getComputedStyle(floatMargin).marginLeft === '23px'" ++
            "    && getComputedStyle(tableRow).marginLeft === 'min(20px, 10%)'" ++
            "    && getComputedStyle(borderBox).width === '100px'" ++
            "    && getComputedStyle(subpixel).width === '161.25px'" ++
            "    && getComputedStyle(constrained).width === '100px'" ++
            "    && getComputedStyle(contents).width === 'auto'" ++
            "    && typedAuto === 'auto' && typedPct === '25%'" ++
            "    && hiddenStyle.marginLeft === 'min(20px, 10%)'" ++
            "    && hiddenStyle.width === 'calc(60% - 20px)';" ++
            "  return ok;" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_used_values",
            *passed,
            *failed,
            "layout-backed-length-percentages",
            ok9,
        );
    }

    std.debug.print(
        "[e2e_computed_style_used_values] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
