import {
    CdpClient,
    checkCase,
    decodePng,
    isBluePixel,
    isRedPixel,
    redBboxInRange,
    shouldRunCase,
    sleepMs,
} from "./batch78_helpers";

const TRANSLATED_HTML: []const u8 =
    "<body style=\"margin:0\">" ++
    "  <header style=\"height:57px\"></header>" ++
    "  <div id=\"portal\"><div id=\"positioner\" style=\"position:absolute;left:0;top:0\">" ++
    "    <div role=\"menu\" style=\"width:144px\">" ++
    "      <div id=\"profile\" role=\"menuitem\" style=\"height:33px\">Profile</div>" ++
    "      <div id=\"appearance\" role=\"menuitem\" style=\"height:33px\">Appearance</div>" ++
    "    </div>" ++
    "  </div></div>" ++
    "  <script>" ++
    "    window.log = [];" ++
    "    for (const t of [\"mouseenter\", \"click\"]) {" ++
    "      document.addEventListener(t, (e) => {" ++
    "        if (e.target.id && e.target.getAttribute(\"role\") === \"menuitem\") log.push(t + \":\" + e.target.id);" ++
    "      }, true);" ++
    "    }" ++
    "    requestAnimationFrame(() => {" ++
    "      document.getElementById(\"positioner\").style.transform = \"translate(840px, 48px)\";" ++
    "      window.positioned = true;" ++
    "    });" ++
    "  </script>";

const BACKDROP_HTML: []const u8 =
    "<html style=\"height:100%\"><body style=\"margin:0;height:100%;overflow:hidden\">" ++
    "  <div style=\"height:100%\"><header style=\"height:57px\"></header></div>" ++
    "  <div id=\"portal\">" ++
    "    <div id=\"backdrop\" role=\"presentation\" style=\"position:fixed;inset:0\"></div>" ++
    "    <div style=\"position:absolute;left:0;top:0;transform:translate(840px,48px)\">" ++
    "      <div role=\"menu\" style=\"width:144px\"><div id=\"appearance\" style=\"height:33px\">Appearance</div></div>" ++
    "    </div>" ++
    "  </div>" ++
    "  <script>" ++
    "    window.clicks = [];" ++
    "    addEventListener(\"click\", (e) => clicks.push(e.target.id));" ++
    "  </script>";

const DASH_MENU_HTML: []const u8 =
    "<html style=\"height:100%\"><body style=\"margin:0;height:100%;overflow:hidden\">" ++
    "  <div style=\"isolation:isolate;height:100%\">" ++
    "    <input id=\"search\" style=\"position:relative;z-index:1;display:block;margin-top:211px;width:940px;height:38px\">" ++
    "  </div>" ++
    "  <div id=\"portal\">" ++
    "    <div id=\"backdrop\" style=\"position:fixed;inset:0\"></div>" ++
    "    <div style=\"position:absolute;left:0;top:0;transform:translate(1060px,53px)\">" ++
    "      <div role=\"menu\" style=\"width:204px;height:256px;pointer-events:none\"><div style=\"height:109px\"></div>" ++
    "        <div id=\"appearance\" style=\"height:33px;pointer-events:auto\">Appearance</div></div>" ++
    "    </div>" ++
    "    <div>" ++
    "      <div style=\"position:absolute;left:0;top:0;transform:translate(910px,162px)\">" ++
    "        <div role=\"menu\" style=\"width:144px\">" ++
    "          <div id=\"light\" style=\"height:33px\">Light mode</div>" ++
    "          <div id=\"dark\" style=\"height:33px\">Dark mode</div>" ++
    "          <div id=\"system\" style=\"height:33px\">System</div>" ++
    "        </div>" ++
    "      </div>" ++
    "    </div>" ++
    "  </div>" ++
    "  <script>" ++
    "    window.clicks = [];" ++
    "    addEventListener(\"click\", (e) => clicks.push(e.target.id));" ++
    "  </script>";

fn checkRedBboxFull(client: *CdpClient, alloc: std.mem.Allocator, html: []const u8): bool {
    if (!client.setViewport(400, 200)) return false;
    if (!client.gotoDataHtmlDomContentLoaded(html, 15000)) return false;
    const png_bytes = client.captureScreenshotPng(alloc) orelse return false;
    defer alloc.free(png_bytes);
    const png = decodePng(alloc, png_bytes) orelse return false;
    defer alloc.free(png.rgba);
    const b = redBboxInRange(png, 0, 200) orelse return false;
    return b.x == 0 && b.y == 50 && b.w == 300 && b.h == 40;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_floating_popup] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "pointer input reaches a popup moved by a transform")) {
        let ok = client.setViewport(1000, 600) &&
            client.gotoDataHtml(TRANSLATED_HTML, 15000) &&
            client.waitForTrue("Reflect.get(window, 'positioned') === true", 5000) &&
            client.evalTrue("document.elementFromPoint(912, 97)?.id === 'appearance' && document.elementFromPoint(72, 49)?.tagName === 'HEADER'");
        if (ok) {
            ok = client.mouseMove(912, 64);
            sleepMs(100);
            ok = ok && client.mouseMove(912, 97);
            sleepMs(100);
            ok = ok && client.clickAt(912, 97);
            ok = ok && client.evalTrue(
                "JSON.stringify(Reflect.get(window, 'log')) === JSON.stringify(['mouseenter:profile', 'mouseenter:appearance', 'click:appearance'])",
            );
        }
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "pointer input reaches a popup moved by a transform",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a popup rendered after its fixed backdrop takes the hits")) {
        const ok = client.setViewport(1000, 600) &&
            client.gotoDataHtml(BACKDROP_HTML, 15000) &&
            client.clickAt(912, 64) &&
            client.clickAt(300, 300) &&
            client.evalTrue(
                "document.elementFromPoint(912, 64)?.id === 'appearance'" ++
                " && document.elementFromPoint(300, 300)?.id === 'backdrop'" ++
                " && JSON.stringify(Reflect.get(window, 'clicks')) === JSON.stringify(['appearance', 'backdrop'])",
            );
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "a popup rendered after its fixed backdrop takes the hits",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "every item of a submenu in a nested portal takes its click")) {
        const ok = client.setViewport(1280, 800) &&
            client.gotoDataHtml(DASH_MENU_HTML, 15000) &&
            client.clickAt(982, 178) &&
            client.clickAt(982, 211) &&
            client.clickAt(982, 244) &&
            client.clickAt(1162, 178) &&
            client.clickAt(300, 228) &&
            client.evalTrue(
                "JSON.stringify(Reflect.get(window, 'clicks')) === JSON.stringify(['light', 'dark', 'system', 'appearance', 'backdrop'])",
            );
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "every item of a submenu in a nested portal takes its click",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "body overflow:hidden does not clip a popup below the body's box")) {
        let ok = false;
        const html =
            "<body style=\"margin:0;overflow:hidden\"><header style=\"height:40px\"></header>" ++
            "<div><div style=\"position:absolute;left:20px;top:80px;width:150px;height:80px;background:#e00\"></div></div>";
        if (client.setViewport(400, 200) && client.gotoDataHtmlDomContentLoaded(html, 15000)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer alloc.free(png.rgba);
                    if (b := redBboxInRange(png, 0, 200)) {
                        ok = b.x == 20 && b.y == 80 && b.w == 150 && b.h == 80;
                    }
                }
            }
        }
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "body overflow:hidden does not clip a popup below the body's box",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a fixed box paints under a later positioned sibling")) {
        let ok = false;
        const html =
            "<body style=\"margin:0\"><div>" ++
            "  <div style=\"position:fixed;left:0;top:0;width:200px;height:100px;background:#e00\"></div>" ++
            "  <div style=\"position:absolute;left:100px;top:50px;width:200px;height:100px;background:#00e\"></div>" ++
            "</div>";
        if (client.setViewport(400, 200) && client.gotoDataHtmlDomContentLoaded(html, 15000)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer alloc.free(png.rgba);
                    ok = isBluePixel(png, 150, 75) && isRedPixel(png, 50, 75);
                }
            }
        }
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "a fixed box paints under a later positioned sibling",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a fixed box still escapes a clipping ancestor")) {
        const nested_hidden =
            "<body style=\"margin:0\"><div id=\"wrap\" style=\"height:20px;overflow:hidden\"><div>" ++
            "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div></div>";
        const direct_hidden =
            "<body style=\"margin:0\"><div style=\"height:20px;overflow:hidden\">" ++
            "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div>";
        const nested_plain =
            "<body style=\"margin:0\"><div id=\"wrap\" style=\"height:20px;\"><div>" ++
            "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div></div>";

        let ok = checkRedBboxFull(*client, alloc, nested_hidden) &&
            checkRedBboxFull(*client, alloc, direct_hidden);
        if (ok) {
            ok = false;
            if (client.setViewport(400, 200) && client.gotoDataHtmlDomContentLoaded(nested_plain, 15000)) {
                const ev = client.evaluate("(() => { const w = document.getElementById('wrap'); if (w) w.style.overflow = 'hidden'; return true; })()") catch "";
                if (ev.len > 0) alloc.free(ev);
                sleepMs(100);
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (png := decodePng(alloc, png_bytes)) {
                        defer alloc.free(png.rgba);
                        if (b := redBboxInRange(png, 0, 200)) {
                            ok = b.x == 0 && b.y == 50 && b.w == 300 && b.h == 40;
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_floating_popup",
            *passed,
            *failed,
            "a fixed box still escapes a clipping ancestor",
            ok,
        );
    }

    std.debug.print("[e2e_floating_popup] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
