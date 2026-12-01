import { CdpClient, checkCase, shouldRunCase } from "./batch92_helpers";

const HTML =
    "<!doctype html>\n" ++
    "<style>\n" ++
    "  body { margin: 0; font: 16px/26px Arial, sans-serif }\n" ++
    "  main { width: 1200px }\n" ++
    "  figure {\n" ++
    "    display: table;\n" ++
    "    float: right;\n" ++
    "    clear: right;\n" ++
    "    border-collapse: collapse;\n" ++
    "    line-height: 0;\n" ++
    "    margin: .5em 0 1.3em 1.4em;\n" ++
    "    text-align: center;\n" ++
    "  }\n" ++
    "  figure > a { display: block; position: relative }\n" ++
    "  .image {\n" ++
    "    width: 250px;\n" ++
    "    height: 167px;\n" ++
    "    margin: 3px;\n" ++
    "    border: 1px solid #c8ccd1;\n" ++
    "  }\n" ++
    "  figcaption {\n" ++
    "    display: table-caption;\n" ++
    "    caption-side: bottom;\n" ++
    "    box-sizing: border-box;\n" ++
    "    padding: 0 6px 6px;\n" ++
    "    border: 1px solid #c8ccd1;\n" ++
    "    border-top: 0;\n" ++
    "    font-size: 88.4%;\n" ++
    "    line-height: 1.4em;\n" ++
    "    text-align: start;\n" ++
    "    word-break: break-word;\n" ++
    "  }\n" ++
    "  table.check { border-collapse: collapse; margin-top: 10px }\n" ++
    "  table.check caption, table.check td { padding: 0; border: 0 }\n" ++
    "  table.check td { height: 20px }\n" ++
    "  #multi { clear: both }\n" ++
    "  #multi .one { width: 100px }\n" ++
    "  #multi .two { width: 150px }\n" ++
    "  #capmin td, #capmin-after td { width: 40px }\n" ++
    "  #capmin caption span, #capmin-after caption span { display: block; width: 180px; height: 1px }\n" ++
    "  #separate { border-collapse: separate; border-spacing: 10px 0 }\n" ++
    "  #separate .one { width: 100px }\n" ++
    "  #separate .two { width: 150px }\n" ++
    "  #separate-margins { border-collapse: separate; border-spacing: 10px 0 }\n" ++
    "  #separate-margins .one { width: 100px }\n" ++
    "  #separate-margins .two { width: 150px }\n" ++
    "  #separate-margins caption { margin-inline: 17px 13px }\n" ++
    "  #fixed-caption-first { table-layout: fixed; width: 250px }\n" ++
    "  #fixed-caption-first .one { width: 100px }\n" ++
    "  #fixed-caption-first .two { width: 150px }\n" ++
    "</style>\n" ++
    "<main>\n" ++
    "  <figure>\n" ++
    "    <a><div class=\"image\"></div></a>\n" ++
    "    <figcaption>King Afonso Henriques reconquered the city from the Almoravid Empire at the 1147 siege of Lisbon.</figcaption>\n" ++
    "  </figure>\n" ++
    "  <p>On 6 August 711, Lisbon was taken by the Muslim forces of the Umayyad Caliphate. These conquerors built many mosques and houses.</p>\n" ++
    "</main>\n" ++
    "<table class=\"check\" id=\"multi\">\n" ++
    "  <tr><td class=\"one\" rowspan=\"2\"></td></tr>\n" ++
    "  <tr><td class=\"two\"></td></tr>\n" ++
    "  <caption>caption</caption>\n" ++
    "</table>\n" ++
    "<table class=\"check\" id=\"capmin\">\n" ++
    "  <caption><span></span></caption>\n" ++
    "  <tr><td></td></tr>\n" ++
    "</table>\n" ++
    "<table class=\"check\" id=\"capmin-after\">\n" ++
    "  <tr><td></td></tr>\n" ++
    "  <caption><span></span></caption>\n" ++
    "</table>\n" ++
    "<table class=\"check\" id=\"separate\">\n" ++
    "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>\n" ++
    "  <caption>caption</caption>\n" ++
    "</table>\n" ++
    "<table class=\"check\" id=\"separate-margins\">\n" ++
    "  <caption>caption</caption>\n" ++
    "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>\n" ++
    "</table>\n" ++
    "<table class=\"check\" id=\"fixed-caption-first\">\n" ++
    "  <caption>caption</caption>\n" ++
    "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>\n" ++
    "</table>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_table_caption_sizing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-floated-table-sizes-its-caption-like-chrome")) {
        const vp_ok = client.setViewport(1200, 600);
        const set_ok = vp_ok && client.setContent(HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const rect = (selector) => {" ++
            "    const element = document.querySelector(selector);" ++
            "    if (!element) return null;" ++
            "    const { x, width, height } = element.getBoundingClientRect();" ++
            "    return { x: Math.round(x), width: Math.round(width), height: Math.round(height) };" ++
            "  };" ++
            "  const inlineRect = (selector) => {" ++
            "    const r = rect(selector);" ++
            "    if (!r) return null;" ++
            "    return { x: r.x, width: r.width };" ++
            "  };" ++
            "  const geometry = {" ++
            "    figure: rect('figure')," ++
            "    image: rect('.image')," ++
            "    caption: rect('figcaption')," ++
            "    multiColumn: {" ++
            "      table: rect('#multi').width," ++
            "      caption: rect('#multi caption').width," ++
            "      cells: [rect('#multi .one').width, rect('#multi .two').width]" ++
            "    }," ++
            "    captionMinimum: {" ++
            "      table: rect('#capmin').width," ++
            "      caption: rect('#capmin caption').width," ++
            "      cell: rect('#capmin td').width" ++
            "    }," ++
            "    captionMinimumAfterRow: {" ++
            "      table: rect('#capmin-after').width," ++
            "      caption: rect('#capmin-after caption').width," ++
            "      cell: rect('#capmin-after td').width" ++
            "    }," ++
            "    separateBorders: {" ++
            "      table: rect('#separate').width," ++
            "      caption: rect('#separate caption').width," ++
            "      cells: [rect('#separate .one').width, rect('#separate .two').width]" ++
            "    }," ++
            "    separateBordersWithMargins: {" ++
            "      table: inlineRect('#separate-margins')," ++
            "      caption: inlineRect('#separate-margins caption')," ++
            "      cells: [inlineRect('#separate-margins .one'), inlineRect('#separate-margins .two')]" ++
            "    }," ++
            "    fixedCaptionFirst: {" ++
            "      table: rect('#fixed-caption-first').width," ++
            "      caption: rect('#fixed-caption-first caption').width," ++
            "      cells: [rect('#fixed-caption-first .one').width, rect('#fixed-caption-first .two').width]" ++
            "    }" ++
            "  };" ++
            "  const expected = {" ++
            "    figure: { x: 942, width: 258, height: 241 }," ++
            "    image: { x: 945, width: 252, height: 169 }," ++
            "    caption: { x: 942, width: 258, height: 66 }," ++
            "    multiColumn: { table: 250, caption: 250, cells: [100, 150] }," ++
            "    captionMinimum: { table: 180, caption: 180, cell: 180 }," ++
            "    captionMinimumAfterRow: { table: 180, caption: 180, cell: 180 }," ++
            "    separateBorders: { table: 280, caption: 280, cells: [100, 150] }," ++
            "    separateBordersWithMargins: {" ++
            "      table: { x: 0, width: 280 }," ++
            "      caption: { x: 17, width: 250 }," ++
            "      cells: [{ x: 10, width: 100 }, { x: 120, width: 150 }]" ++
            "    }," ++
            "    fixedCaptionFirst: { table: 250, caption: 250, cells: [100, 150] }" ++
            "  };" ++
            "  return JSON.stringify(geometry) === JSON.stringify(expected);" ++
            "})()",
        );
        checkCase(
            "e2e_table_caption_sizing",
            *passed,
            *failed,
            "a-floated-table-sizes-its-caption-like-chrome",
            ok,
        );
    }

    std.debug.print("[e2e_table_caption_sizing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
