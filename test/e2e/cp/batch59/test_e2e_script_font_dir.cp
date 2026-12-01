import { CdpClient, checkCase, shouldRunCase } from "./batch59_helpers";

const FONT_DIR_HTML: []const u8 =
    "<meta charset=\"utf-8\">" ++
    "<p id=\"encoded-hebrew\">&#x05D0;</p>" ++
    "<div id=\"inherited\" dir=\"rtl\"><span id=\"inherited-child\">latin</span></div>" ++
    "<div id=\"auto-pruned\" dir=\"auto\"><span dir=\"ltr\">latin</span>اختبر</div>" ++
    "<div id=\"mutable\" dir=\"auto\">latin</div>" ++
    "<input id=\"input-auto\" dir=\"auto\" value=\"latin\" placeholder=\"اختبر\">" ++
    "<textarea id=\"textarea-auto\" dir=\"auto\">latin</textarea>" ++
    "<div id=\"shadow-host\" dir=\"rtl\"></div>" ++
    "<script>" ++
    "  const root = document.getElementById(\"shadow-host\").attachShadow({ mode: \"open\" });" ++
    "  root.innerHTML = '<span id=\"shadow-child\">latin</span>';" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_font_dir] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "script font references and :dir()";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.setContent(FONT_DIR_HTML);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const inherited = document.getElementById('inherited-child');" ++
                "  const autoEl = document.getElementById('auto-pruned');" ++
                "  const mutable = document.getElementById('mutable');" ++
                "  const shadow = document.getElementById('shadow-host').shadowRoot.getElementById('shadow-child');" ++
                "  const input = document.getElementById('input-auto');" ++
                "  const textarea = document.getElementById('textarea-auto');" ++
                "  const beforeMutation = mutable.matches(':dir(ltr)');" ++
                "  const inputPlaceholderIgnored = ((input.value = ''), input.matches(':dir(ltr)'));" ++
                "  mutable.textContent = 'اختبر';" ++
                "  input.value = 'اختبر';" ++
                "  textarea.value = 'اختبر';" ++
                "  return inherited.matches(':dir(rtl)') === true" ++
                "    && autoEl.matches(':dir(rtl)') === true" ++
                "    && shadow.matches(':dir(rtl)') === true" ++
                "    && beforeMutation === true" ++
                "    && inputPlaceholderIgnored === true" ++
                "    && mutable.matches(':dir(rtl)') === true" ++
                "    && input.matches(':dir(rtl)') === true" ++
                "    && textarea.matches(':dir(rtl)') === true;" ++
                "})()",
            );
        }
        if (ok) {
            const dump = client.send("Kitesurf.getFontFaces", "{}") catch "";
            defer if (dump.len > 0) alloc.free(dump);
            ok = std.mem.indexOf(u8, dump, "Noto Sans Hebrew") != null;
        }
        checkCase("e2e_script_font_dir", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_script_font_dir] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
