import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch41_helpers";

fn checkScreenshotPixel(client: *CdpClient, alloc: std.mem.Allocator, x: u32, y: u32): bool {
    const png_bytes = client.captureScreenshotPng(alloc) orelse return false;
    defer alloc.free(png_bytes);
    const png = decodePng(alloc, png_bytes) orelse return false;
    let dec_buf = png;
    defer dec_buf.deinit(alloc);
    return dec_buf.pixelEq(x, y, 255, 0, 0, 255);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_positioning_regressions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "hit-tests children inside a padded inline root";
    if (shouldRunCase(case_filter, c1)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #nav {" ++
            "    width: 800px;" ++
            "    height: 50px;" ++
            "    margin: 0;" ++
            "    padding: 0 200px;" ++
            "    font-size: 0;" ++
            "  }" ++
            "  #nav > li { display: inline-block; width: 100px; height: 50px }" ++
            "  #nav a { display: inline-block; width: 100%; height: 50px; font-size: 16px }" ++
            "</style>" ++
            "<ul id=\"nav\"><li><a href=\"#\">First</a></li><li id=\"target\"><a id=\"target-link\" href=\"#\">Target</a></li></ul>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rect = document.getElementById('target-link').getBoundingClientRect();" ++
            "  const el = document.elementFromPoint(rect.x + rect.width / 2, rect.y + rect.height / 2);" ++
            "  return !!el && el.id === 'target-link';" ++
            "})()",
        );
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c1, ok);
    }

    const c2 = "applies relative offsets to inline blocks";
    if (shouldRunCase(case_filter, c2)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #host { width: 600px; height: 100px; background: #eef2f5 }" ++
            "  #button {" ++
            "    display: inline-block;" ++
            "    vertical-align: top;" ++
            "    position: relative;" ++
            "    left: 50%;" ++
            "    top: 50%;" ++
            "    transform: translate(-50%, -50%);" ++
            "    width: 100px;" ++
            "    height: 20px;" ++
            "    background: #f00;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"host\"><a id=\"button\" href=\"#\">Button</a></div>";
        const ok = client.loadLayoutPage(html) && checkScreenshotPixel(*client, alloc, 260, 50);
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c2, ok);
    }

    const c3 = "resolves relative percentages inside fixed viewport boxes";
    if (shouldRunCase(case_filter, c3)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0; width: 800px; height: 600px }" ++
            "  #overlay { position: fixed; inset: 0; background: #eef2f5 }" ++
            "  #form {" ++
            "    position: relative;" ++
            "    top: 50%;" ++
            "    left: 50%;" ++
            "    transform: translate(-50%, -50%);" ++
            "    width: 200px;" ++
            "    height: 40px;" ++
            "    background: #f00;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"overlay\"><form id=\"form\"></form></div>";
        const ok = client.loadLayoutPage(html) && checkScreenshotPixel(*client, alloc, 400, 300);
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c3, ok);
    }

    const c4 = "resolves relative percentages against an asymmetric fixed parent";
    if (shouldRunCase(case_filter, c4)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0; width: 800px; height: 600px }" ++
            "  #overlay {" ++
            "    position: fixed;" ++
            "    top: 20px;" ++
            "    right: 0;" ++
            "    bottom: 60px;" ++
            "    left: 0;" ++
            "    background: #eef2f5;" ++
            "  }" ++
            "  #form {" ++
            "    position: relative;" ++
            "    top: 50%;" ++
            "    left: 50%;" ++
            "    transform: translate(-50%, -50%);" ++
            "    width: 200px;" ++
            "    height: 40px;" ++
            "    background: #f00;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"overlay\"><form id=\"form\"></form></div>";
        const ok = client.loadLayoutPage(html) && checkScreenshotPixel(*client, alloc, 400, 280);
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c4, ok);
    }

    const c5 = "keeps fixed viewport percentages stable when content overflows";
    if (shouldRunCase(case_filter, c5)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0; width: 800px; height: 600px }" ++
            "  #overlay { position: fixed; inset: 0; background: #eef2f5 }" ++
            "  #long { height: 4000px; visibility: hidden }" ++
            "  #form {" ++
            "    position: relative;" ++
            "    top: 50%;" ++
            "    left: 50%;" ++
            "    transform: translate(-50%, -50%);" ++
            "    width: 200px;" ++
            "    height: 40px;" ++
            "    background: #f00;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"overlay\"><form id=\"form\"></form><div id=\"long\"></div></div>";
        const ok = client.loadLayoutPage(html) && checkScreenshotPixel(*client, alloc, 400, 300);
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c5, ok);
    }

    const c6 = "centers a floated relative header label group after an inline logo";
    if (shouldRunCase(case_filter, c6)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #column { float: left; width: 800px }" ++
            "  #header { height: 100px; position: relative }" ++
            "  #logo {" ++
            "    display: inline-block;" ++
            "    position: relative;" ++
            "    top: 50%;" ++
            "    transform: translateY(-50%);" ++
            "    width: 220px;" ++
            "    height: 33px;" ++
            "    line-height: 0;" ++
            "    font-size: 0;" ++
            "    margin: 0;" ++
            "  }" ++
            "  #labels {" ++
            "    float: right;" ++
            "    position: relative;" ++
            "    left: 25px;" ++
            "    top: 50%;" ++
            "    transform: translateY(-50%);" ++
            "    width: 200px;" ++
            "    line-height: 20px;" ++
            "    background: #f00;" ++
            "  }" ++
            "  #labels > span { display: inline-block; padding: 5px 0; margin-left: 40px }" ++
            "</style>" ++
            "<div id=\"column\"><div id=\"header\"><h1 id=\"logo\"></h1><div id=\"labels\"><span>English</span><span>Aplicações</span></div></div></div>";
        const ok = client.loadLayoutPage(html) &&
            client.evalTrue("Math.round(document.getElementById('labels').getBoundingClientRect().x) === 625") &&
            checkScreenshotPixel(*client, alloc, 725, 35);
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c6, ok);
    }

    const c7 = "resolves relative percentages against used non-length heights";
    if (shouldRunCase(case_filter, c7)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  .outer { height: 200px }" ++
            "  .parent { width: 100px }" ++
            "  #percent { height: 100% }" ++
            "  #flex { display: flex }" ++
            "  .child {" ++
            "    display: inline-block;" ++
            "    position: relative;" ++
            "    top: 50%;" ++
            "    width: 10px;" ++
            "    height: 10px;" ++
            "  }" ++
            "</style>" ++
            "<div class=\"outer\"><div id=\"percent\" class=\"parent\"><span class=\"child\"></span></div></div>" ++
            "<div id=\"flex\" class=\"outer\"><div id=\"stretched\" class=\"parent\"><span class=\"child\"></span></div></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const check = (id) => {" ++
            "    const parent = document.getElementById(id);" ++
            "    const child = parent.firstElementChild;" ++
            "    return child.getBoundingClientRect().top - parent.getBoundingClientRect().top === 107;" ++
            "  };" ++
            "  return check('percent') && check('stretched');" ++
            "})()",
        );
        checkCase("e2e_inline_positioning_regressions", *passed, *failed, c7, ok);
    }

    std.debug.print("[e2e_inline_positioning_regressions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
