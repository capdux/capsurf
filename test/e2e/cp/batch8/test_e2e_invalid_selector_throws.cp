import { CdpClient, checkCase, shouldRunCase } from "./batch8_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_invalid_selector_throws] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: querySelector throws SyntaxError on invalid pseudo constructs
    if (shouldRunCase(case_filter, "querySelector-throws-syntax-error-on-invalid-pseudo-constructs")) {
        const ok1 = client.evalTrue(
            "(() => {" ++
            "  const t = (sel) => { try { document.querySelector(sel); return 'ok'; } catch (e) { return e.name; } };" ++
            "  return t('::before *') === 'SyntaxError'" ++
            "    && t('::before::selection') === 'SyntaxError'" ++
            "    && t('::selection.a') === 'SyntaxError'" ++
            "    && t('::marker + div') === 'SyntaxError'" ++
            "    && t('!!') === 'SyntaxError'" ++
            "    && t('::before') === 'ok'" ++
            "    && t('::selection') === 'ok'" ++
            "    && t('div > a') === 'ok';" ++
            "})()",
        );
        checkCase(
            "e2e_invalid_selector_throws",
            *passed,
            *failed,
            "querySelector-throws-syntax-error-on-invalid-pseudo-constructs",
            ok1,
        );
    }

    // Case 2: querySelectorAll returns an empty NodeList for a valid pseudo-element
    if (shouldRunCase(case_filter, "querySelectorAll-returns-empty-nodelist-for-valid-pseudo-element")) {
        const ok2 = client.evalTrue(
            "(() => {" ++
            "  const okShape = (list) => (list instanceof NodeList) && !Array.isArray(list) && list.length === 0;" ++
            "  return okShape(document.querySelectorAll('::before'))" ++
            "    && okShape(document.documentElement.querySelectorAll('div::after'));" ++
            "})()",
        );
        checkCase(
            "e2e_invalid_selector_throws",
            *passed,
            *failed,
            "querySelectorAll-returns-empty-nodelist-for-valid-pseudo-element",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_invalid_selector_throws] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
