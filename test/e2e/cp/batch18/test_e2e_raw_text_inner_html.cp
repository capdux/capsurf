import { CdpClient, checkCase, shouldRunCase } from "./batch18_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_raw_text_inner_html] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "raw-text-elements-serialize-innerhtml-without-escaping")) {
        const set_ok = client.setContent(
            "<script id=\"tpl\" type=\"text/x-not-javascript\">if (a && b < c) run('x > y');</script>" ++
            "<style id=\"css\">.a > .b { content: \"&\"; }</style>" ++
            "<pre id=\"pre\">&lt;NAME&gt; &amp; co</pre>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const source = \"if (a && b < c) run('x > y');\";" ++
            "  const script = document.getElementById('tpl');" ++
            "  const style = document.getElementById('css');" ++
            "  const pre = document.getElementById('pre');" ++
            "  if (!script || !style || !pre) return false;" ++
            "  return script.innerHTML === source" ++
            "    && script.textContent === source" ++
            "    && style.innerHTML === '.a > .b { content: \"&\"; }'" ++
            "    && script.outerHTML === '<script id=\"tpl\" type=\"text/x-not-javascript\">' + source + '</script>'" ++
            "    && pre.textContent === '<NAME> & co'" ++
            "    && pre.innerHTML === '&lt;NAME&gt; &amp; co';" ++
            "})()",
        );
        checkCase(
            "e2e_raw_text_inner_html",
            *passed,
            *failed,
            "raw-text-elements-serialize-innerhtml-without-escaping",
            ok,
        );
    }

    std.debug.print("[e2e_raw_text_inner_html] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
