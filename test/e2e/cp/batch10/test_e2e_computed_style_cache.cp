import { CdpClient, checkCase, shouldRunCase } from "./batch10_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_computed_style_cache] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: computed style cache same-turn writes and pseudo keys
    if (shouldRunCase(case_filter, "computed-style-cache-same-turn-and-pseudo")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  #t { width: 10px; color: rgb(1, 2, 3); }" ++
            "  #t::before { content: \"x\"; width: 90px; color: rgb(9, 9, 9); }" ++
            "  #t.go { width: 70px; }" ++
            "</style>" ++
            "<div id=\"t\">x</div>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const t = document.getElementById('t');" ++
            "  if (!t) return false;" ++
            "  const before = getComputedStyle(t).width;" ++
            "  t.style.width = '50px';" ++
            "  const afterInline = getComputedStyle(t).width;" ++
            "  t.style.width = '60px';" ++
            "  const afterSecond = getComputedStyle(t).width;" ++
            "  const colorAfterWrites = getComputedStyle(t).color;" ++
            "  t.style.width = '';" ++
            "  const elemWidth = getComputedStyle(t).width;" ++
            "  const pseudoWidth = getComputedStyle(t, '::before').width;" ++
            "  const elemWidthAgain = getComputedStyle(t).width;" ++
            "  const pseudoColor = getComputedStyle(t, '::before').color;" ++
            "  return before === '10px'" ++
            "    && afterInline === '50px'" ++
            "    && afterSecond === '60px'" ++
            "    && colorAfterWrites === 'rgb(1, 2, 3)'" ++
            "    && elemWidth === '10px'" ++
            "    && pseudoWidth === '90px'" ++
            "    && elemWidthAgain === '10px'" ++
            "    && pseudoColor === 'rgb(9, 9, 9)';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_cache",
            *passed,
            *failed,
            "computed-style-cache-same-turn-and-pseudo",
            ok1,
        );
    }

    // Case 2: cross-task classList invalidation
    if (shouldRunCase(case_filter, "computed-style-cache-cross-task-cascade")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  #t { width: 10px; color: rgb(1, 2, 3); }" ++
            "  #t.go { width: 70px; }" ++
            "</style>" ++
            "<div id=\"t\">x</div>",
        );
        const ok2 = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const t = document.getElementById('t');" ++
            "  if (!t) return false;" ++
            "  const seed = getComputedStyle(t).width;" ++
            "  t.classList.add('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 0));" ++
            "  return seed === '10px' && getComputedStyle(t).width === '70px';" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_cache",
            *passed,
            *failed,
            "computed-style-cache-cross-task-cascade",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_computed_style_cache] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
