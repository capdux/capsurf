import { CdpClient, checkCase, shouldRunCase } from "./batch6_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_template_content_parse] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: parsed templates keep their content
    if (shouldRunCase(case_filter, "template-content-parse")) {
        let ok1 = false;
        const html =
            "<!doctype html>" ++
            "<template id=\"markup\"><p class=\"x\">from markup</p></template>" ++
            "<div id=\"host\"><template shadowrootmode=\"open\"><span id=\"inner\">shadow</span></template></div>" ++
            "<div id=\"mount\"></div>";
        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const markup = document.getElementById('markup');" ++
                "  const mount = document.getElementById('mount');" ++
                "  mount.innerHTML = '<template id=\"dyn\"><b>from innerHTML</b></template>';" ++
                "  const dyn = document.getElementById('dyn');" ++
                "  const host = document.getElementById('host');" ++
                "  const markupTxt = markup.content.querySelector('.x')?.textContent ?? null;" ++
                "  const dynTxt = dyn.content.querySelector('b')?.textContent ?? null;" ++
                "  const shadowTxt = host.shadowRoot?.getElementById('inner')?.textContent ?? null;" ++
                "  return markupTxt === 'from markup'" ++
                "    && markup.childNodes.length === 0" ++
                "    && (document.querySelector('.x') !== null) === false" ++
                "    && dynTxt === 'from innerHTML'" ++
                "    && shadowTxt === 'shadow';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_template_content_parse",
            *passed,
            *failed,
            "template-content-parse",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_template_content_parse] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
