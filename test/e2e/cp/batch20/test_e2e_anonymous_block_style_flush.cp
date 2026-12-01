import { CdpClient, checkCase, shouldRunCase } from "./batch20_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_anonymous_block_style_flush] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "inserted inline img beside a block keeps its attribute size under a running animation")) {
        const set_ok = client.setContent(
            "<style>@keyframes nudge { to { transform: translateY(10px) } }" ++
            " #anim { animation: nudge 7s infinite alternate }</style>" ++
            "<div id=anim>animated</div>",
        );
        const w1 = set_ok && client.evalTrue("typeof document.getElementById('anim').getBoundingClientRect().width === 'number'");
        const w2 = w1 && client.evalTrue("typeof document.getElementById('anim').getBoundingClientRect().width === 'number'");
        const ok = w2 && client.evalTrue(
            "(() => {" ++
            "  const src = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC';" ++
            "  document.body.innerHTML = '<img id=img width=64 height=64 src=\"' + src + '\"><div>block</div>';" ++
            "  const rect = document.getElementById('img').getBoundingClientRect();" ++
            "  return rect.width === 64 && rect.height === 64;" ++
            "})()",
        );
        checkCase(
            "e2e_anonymous_block_style_flush",
            *passed,
            *failed,
            "inserted inline img beside a block keeps its attribute size under a running animation",
            ok,
        );
    }

    std.debug.print("[e2e_anonymous_block_style_flush] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
