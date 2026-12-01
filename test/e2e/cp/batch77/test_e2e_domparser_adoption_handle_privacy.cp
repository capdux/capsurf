import { CdpClient, checkCase, shouldRunCase } from "./batch77_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_domparser_adoption_handle_privacy] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "adoption never hands a parser handle to a page-visible wrapper")) {
        const set_ok = client.setContent("<div id=\"host\"></div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const host = document.getElementById('host');" ++
            "  const forgedDom = { nodeInfo: () => ({ nodeType: 1, nodeName: 'SPAN', attributes: [] }) };" ++
            "  const forged = { _dom: forgedDom, _id: -1, nodeType: 1 };" ++
            "  let forgedError = '';" ++
            "  try {" ++
            "    Reflect.apply(host.appendChild, host, [forged]);" ++
            "  } catch (error) {" ++
            "    forgedError = error.name;" ++
            "  }" ++
            "  const parsed = new DOMParser().parseFromString('<b data-x=\"1\">hi</b>', 'text/html');" ++
            "  const real = parsed.querySelector('b');" ++
            "  const text = parsed.createTextNode('hi');" ++
            "  const appended = host.appendChild(real);" ++
            "  host.appendChild(text);" ++
            "  return forged._dom === forgedDom" ++
            "    && forgedError === 'TypeError'" ++
            "    && typeof Reflect.get(real, '_dom') === 'undefined'" ++
            "    && appended === real" ++
            "    && real.getAttribute('data-x') === '1'" ++
            "    && text.textContent === 'hi'" ++
            "    && host.textContent === 'hi';" ++
            "})()",
        );
        checkCase(
            "e2e_domparser_adoption_handle_privacy",
            *passed,
            *failed,
            "adoption never hands a parser handle to a page-visible wrapper",
            ok,
        );
    }

    std.debug.print("[e2e_domparser_adoption_handle_privacy] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
