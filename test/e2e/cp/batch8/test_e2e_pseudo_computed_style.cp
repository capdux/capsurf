import { CdpClient, checkCase, shouldRunCase } from "./batch8_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pseudo_computed_style] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: getComputedStyle resolves ::marker, ::before and ::selection
    if (shouldRunCase(case_filter, "getComputedStyle-resolves-marker-before-selection")) {
        const ok1 = client.evalTrue(
            "(() => {" ++
            "  document.head.insertAdjacentHTML('beforeend', `<style>" ++
            "    li::marker { color: rgb(0, 128, 0); font-size: 20px; }" ++
            "    .b::before { content: \"x\"; color: rgb(255, 0, 0); }" ++
            "    .s::selection { background-color: rgb(0, 0, 255); }" ++
            "  </style>`);" ++
            "  document.body.innerHTML = '<ul><li id=li class=\"s\">item</li></ul><div class=\"b\" id=b>t</div>';" ++
            "  const li = document.getElementById('li');" ++
            "  const b = document.getElementById('b');" ++
            "  li.style.color = 'rgb(7, 8, 9)';" ++
            "  return getComputedStyle(li, '::marker').color === 'rgb(0, 128, 0)'" ++
            "    && getComputedStyle(li, '::marker').fontSize === '20px'" ++
            "    && getComputedStyle(b, '::before').color === 'rgb(255, 0, 0)'" ++
            "    && getComputedStyle(li, '::selection').backgroundColor === 'rgb(0, 0, 255)'" ++
            "    && getComputedStyle(li).color === 'rgb(7, 8, 9)'" ++
            "    && getComputedStyle(b, ':before').color === 'rgb(255, 0, 0)'" ++
            "    && getComputedStyle(li, '::before').color === 'rgb(7, 8, 9)'" ++
            "    && getComputedStyle(li, '::before').display === 'inline';" ++
            "})()",
        );
        checkCase(
            "e2e_pseudo_computed_style",
            *passed,
            *failed,
            "getComputedStyle-resolves-marker-before-selection",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_pseudo_computed_style] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
