import { CdpClient, checkCase, shouldRunCase } from "./batch15_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inner_text_getter] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: innerText getter follows the rendered-text collection steps
    if (shouldRunCase(case_filter, "inner-text-collection-steps")) {
        const set_ok = client.setContent(
            "<div id=\"a\">  abc\n   def  </div>" ++
            "<div id=\"b\">abc <br> def</div>" ++
            "<div id=\"c\"><div>abc</div><p>def</p>ghi</div>" ++
            "<div id=\"d\">abc<span style=\"display:none\">hidden</span><span style=\"visibility:hidden\">gone</span>def</div>" ++
            "<pre id=\"e\">a  b\nc</pre>" ++
            "<table id=\"f\"><tr><td>a</td><td>b</td></tr><tr><td>c</td></tr></table>" ++
            "<div id=\"g\" style=\"display:none\">raw  text</div>" ++
            "<p id=\"status\">init</p>" ++
            "<script>" ++
            "  var report = {};" ++
            "  function t(id) { return document.getElementById(id).innerText; }" ++
            "  report.collapse = t('a') === 'abc def';" ++
            "  report.hardBreak = t('b') === 'abc\\ndef';" ++
            "  report.blocks = t('c') === 'abc\\n\\ndef\\n\\nghi';" ++
            "  report.hidden = t('d') === 'abcdef';" ++
            "  report.pre = t('e') === 'a  b\\nc';" ++
            "  report.table = t('f') === 'a\\tb\\nc';" ++
            "  report.notRenderedFallsBack = t('g') === 'raw  text';" ++
            "  globalThis.__itReport = JSON.stringify(report);" ++
            "  document.getElementById('status').textContent = 'done';" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__itReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return (" ++
            "    r.collapse === true &&" ++
            "    r.hardBreak === true &&" ++
            "    r.blocks === true &&" ++
            "    r.hidden === true &&" ++
            "    r.pre === true &&" ++
            "    r.table === true &&" ++
            "    r.notRenderedFallsBack === true" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_inner_text_getter",
            *passed,
            *failed,
            "inner-text-collection-steps",
            ok,
        );
    }

    std.debug.print(
        "[e2e_inner_text_getter] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
