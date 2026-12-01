import { CdpClient, checkCase, shouldRunCase } from "./batch13_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_domparser_fragment_remove_child] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: DOMParser fragments do not remove nodes owned by another parent
    if (shouldRunCase(case_filter, "domparser-fragment-remove-child")) {
        const set_ok = client.setContent("<p>Parsed fragment removal</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const parsed = new DOMParser().parseFromString('<div><span></span></div>', 'text/html');" ++
            "  const fragment = parsed.createDocumentFragment();" ++
            "  const parent = parsed.querySelector('div');" ++
            "  const child = parent.firstChild;" ++
            "  let errorName = null;" ++
            "  try {" ++
            "    fragment.removeChild(child);" ++
            "  } catch (error) {" ++
            "    errorName = error.name;" ++
            "  }" ++
            "  const fragmentChild = parsed.createElement('em');" ++
            "  fragment.appendChild(fragmentChild);" ++
            "  const removedFragmentChild = fragment.removeChild(fragmentChild);" ++
            "  return (" ++
            "    errorName === 'NotFoundError' &&" ++
            "    child.parentNode === parent &&" ++
            "    removedFragmentChild === fragmentChild &&" ++
            "    fragment.childNodes.length === 0" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_domparser_fragment_remove_child",
            *passed,
            *failed,
            "domparser-fragment-remove-child",
            ok,
        );
    }

    std.debug.print(
        "[e2e_domparser_fragment_remove_child] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
