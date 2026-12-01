import { CdpClient, checkCase, shouldRunCase } from "./batch80_helpers";

const FONT_FACE_URL: []const u8 = "https://ks.invalid/__fixtures/font-face.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_svg_vertical_align] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case1 = "inline SVG honors vertical-align: middle";
    if (shouldRunCase(case_filter, case1)) {
        let ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; font: 20px/28px sans-serif; }" ++
            "  .row { margin: 20px; }" ++
            "  svg { width: 16px; height: 16px; }" ++
            "  .middle { vertical-align: middle; }" ++
            "  .baseline { vertical-align: baseline; }" ++
            "  .large { font-size: 40px; }" ++
            "  .nested-parent { font-size: 40px; }" ++
            "</style>" ++
            "<div id=text class=row>text <svg id=text-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=text-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
            "<div id=icon class=row><svg id=icon-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=icon-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
            "<div id=mixed class=row><span class=large>large</span><svg id=mixed-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=mixed-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
            "<div id=nested class=row><span class=nested-parent><svg id=nested-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=nested-baseline class=baseline viewBox=\"0 0 16 16\"></svg></span></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const middleMinusBaseline = (name) => {" ++
                "    const middle = document.querySelector('#' + name + '-middle').getBoundingClientRect();" ++
                "    const baseline = document.querySelector('#' + name + '-baseline').getBoundingClientRect();" ++
                "    return middle.top - baseline.top;" ++
                "  };" ++
                "  const shift = {" ++
                "    text: middleMinusBaseline('text')," ++
                "    icon: middleMinusBaseline('icon')," ++
                "    mixed: middleMinusBaseline('mixed')," ++
                "    nested: middleMinusBaseline('nested')," ++
                "  };" ++
                "  return shift.text > 0 &&" ++
                "    Math.abs(shift.text - shift.icon) < 0.5 &&" ++
                "    Math.abs(shift.text - shift.mixed) < 0.5 &&" ++
                "    Math.abs(shift.nested - shift.text) > 0.5;" ++
                "})()",
            );
        }
        checkCase("e2e_inline_svg_vertical_align", *passed, *failed, case1, ok);
    }

    const case2 = "inline SVG middle alignment uses an intervening font family";
    if (shouldRunCase(case_filter, case2)) {
        let ok = client.gotoLoad(FONT_FACE_URL, 30000);
        if (ok) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  await document.fonts.ready;" ++
                "  const svg = 'http://www.w3.org/2000/svg';" ++
                "  const middleMinusBaseline = (fontFamily) => {" ++
                "    const row = document.createElement('div');" ++
                "    const parent = document.createElement('span');" ++
                "    parent.style.cssText = 'font: 100px/120px ' + fontFamily + ';';" ++
                "    const makeIcon = (verticalAlign) => {" ++
                "      const icon = document.createElementNS(svg, 'svg');" ++
                "      icon.setAttribute('viewBox', '0 0 16 16');" ++
                "      icon.style.cssText = 'width: 16px; height: 16px; vertical-align: ' + verticalAlign + ';';" ++
                "      return icon;" ++
                "    };" ++
                "    const middle = makeIcon('middle');" ++
                "    const baseline = makeIcon('baseline');" ++
                "    parent.append(middle, baseline);" ++
                "    row.append(parent);" ++
                "    document.body.append(row);" ++
                "    return middle.getBoundingClientRect().top - baseline.getBoundingClientRect().top;" ++
                "  };" ++
                "  const s = middleMinusBaseline('serif');" ++
                "  const b = middleMinusBaseline('\"Bungee\"');" ++
                "  return Math.abs(s - b) > 0.5;" ++
                "})()",
            );
        }
        checkCase("e2e_inline_svg_vertical_align", *passed, *failed, case2, ok);
    }

    std.debug.print("[e2e_inline_svg_vertical_align] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
