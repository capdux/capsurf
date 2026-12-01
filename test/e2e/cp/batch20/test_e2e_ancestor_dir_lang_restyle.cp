import { CdpClient, checkCase, shouldRunCase, readPngPixel } from "./batch20_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_ancestor_dir_lang_restyle] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "dir and lang writes restyle inherited and sibling selector matches")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  #rtl:dir(rtl) + span, #ltr:dir(ltr) + span," ++
            "  #self:dir(rtl) + span, #fr:lang(fr) + span { background: lime; }" ++
            "</style>" ++
            "<div id=\"a\"><div><div id=\"rtl\"></div><span id=\"rtl-s\">x</span></div></div>" ++
            "<div id=\"b\" dir=\"rtl\"><div><div id=\"ltr\"></div><span id=\"auto-s\">x</span></div></div>" ++
            "<div><div id=\"self\"></div><span id=\"self-s\">x</span></div>" ++
            "<div id=\"c\" lang=\"en\"><div><div id=\"fr\"></div><span id=\"fr-s\">x</span></div></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const LIME = 'rgb(0, 255, 0)';" ++
            "  const bg = (id) => {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) throw new Error('#' + id + ' missing');" ++
            "    return getComputedStyle(el).backgroundColor;" ++
            "  };" ++
            "  const before = [bg('rtl-s'), bg('auto-s'), bg('self-s'), bg('fr-s')];" ++
            "  if (before.includes(LIME)) return false;" ++
            "  document.getElementById('a')?.setAttribute('dir', 'rtl');" ++
            "  document.getElementById('b')?.setAttribute('dir', 'auto');" ++
            "  document.getElementById('self')?.setAttribute('dir', 'rtl');" ++
            "  document.getElementById('c')?.setAttribute('lang', 'fr');" ++
            "  return bg('rtl-s') === LIME" ++
            "    && bg('auto-s') === LIME" ++
            "    && bg('self-s') === LIME" ++
            "    && bg('fr-s') === LIME;" ++
            "})()",
        );
        checkCase(
            "e2e_ancestor_dir_lang_restyle",
            *passed,
            *failed,
            "dir and lang writes restyle inherited and sibling selector matches",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an inline dir write paints an inherited :dir() sibling rule")) {
        const set_ok = client.setContent(
            "<!doctype html><style>" ++
            "  html, body { margin: 0 }" ++
            "  #outer { direction: ltr }" ++
            "  #subject:dir(rtl) + span { background-color: lime }" ++
            "  #target { font: 16px/24px sans-serif }" ++
            "</style>" ++
            "<div id=\"outer\" style=\"-webkit-locale: 'en'\">" ++
            "  <div><div id=\"subject\"></div><span id=\"target\">&nbsp;latin</span></div>" ++
            "</div>" ++
            "<script>" ++
            "  const outer = document.getElementById(\"outer\");" ++
            "  outer.offsetTop;" ++
            "  outer.setAttribute(\"dir\", \"rtl\");" ++
            "</script>",
        );
        let ok = false;
        if (set_ok) {
            if (png := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png);
                if (px := readPngPixel(alloc, png, 1, 10)) {
                    ok = (px.r == 0 && px.g == 255 && px.b == 0 && px.a == 255);
                }
            }
        }
        checkCase(
            "e2e_ancestor_dir_lang_restyle",
            *passed,
            *failed,
            "an inline dir write paints an inherited :dir() sibling rule",
            ok,
        );
    }

    std.debug.print("[e2e_ancestor_dir_lang_restyle] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
