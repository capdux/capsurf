import { CdpClient, checkCase, shouldRunCase } from "./batch64_helpers";

const HTML_TEXT_SETTERS: []const u8 =
    "<div id=\"a\"></div>" ++
    "<div id=\"b\"></div>" ++
    "<div id=\"c\"></div>" ++
    "<p id=\"status\">init</p>" ++
    "<script>" ++
    "  var report = {};" ++
    "  var a = document.getElementById(\"a\");" ++
    "  a.innerText = \"abc\\r\\ndef\\nghi\";" ++
    "  report.innerTextBr = a.innerHTML === \"abc<br>def<br>ghi\";" ++
    "  a.innerText = null;" ++
    "  report.innerTextNull = a.innerHTML === \"\";" ++
    "  a.innerText = undefined;" ++
    "  report.innerTextUndefined = a.innerHTML === \"undefined\";" ++
    "  var b = document.getElementById(\"b\");" ++
    "  b.append(\"A\", \"B\", document.createElement(\"span\"), \"D\", \"E\");" ++
    "  b.childNodes[2].outerText = \"Replaced\";" ++
    "  report.outerTextMerge =" ++
    "    b.innerHTML === \"ABReplacedDE\" &&" ++
    "    b.childNodes.length === 3 &&" ++
    "    b.childNodes[1].data === \"BReplacedD\";" ++
    "  var c = document.getElementById(\"c\");" ++
    "  c.appendChild(document.createElement(\"span\"));" ++
    "  c.childNodes[0].outerText = \"\\n\\r\\n\\r\";" ++
    "  report.outerTextBrs =" ++
    "    c.childNodes.length === 3 && c.innerHTML === \"<br><br><br>\";" ++
    "  var threw = false;" ++
    "  try { document.createElement(\"span\").outerText = \"\"; }" ++
    "  catch (e) { threw = e && e.name === \"NoModificationAllowedError\"; }" ++
    "  report.outerTextDetachedThrows = threw;" ++
    "  var svg = document.createElementNS(\"http://www.w3.org/2000/svg\", \"svg\");" ++
    "  svg.innerText = \"abc\";" ++
    "  report.svgInnerTextExpando = svg.innerHTML === \"\" && svg.innerText === \"abc\";" ++
    "  globalThis.__tsReport = JSON.stringify(report);" ++
    "  document.getElementById(\"status\").textContent = \"done\";" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_text_setters] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "innerText/outerText setters follow the HTML fragment steps")) {
        const set_ok = client.setContent(HTML_TEXT_SETTERS);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__tsReport || '{}');" ++
            "  return r.innerTextBr === true" ++
            "    && r.innerTextNull === true" ++
            "    && r.innerTextUndefined === true" ++
            "    && r.outerTextMerge === true" ++
            "    && r.outerTextBrs === true" ++
            "    && r.outerTextDetachedThrows === true" ++
            "    && r.svgInnerTextExpando === true;" ++
            "})()",
        );
        checkCase(
            "e2e_text_setters",
            *passed,
            *failed,
            "innerText/outerText setters follow the HTML fragment steps",
            ok,
        );
    }

    std.debug.print("[e2e_text_setters] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
