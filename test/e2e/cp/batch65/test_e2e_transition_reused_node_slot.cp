import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch65_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_transition_reused_node_slot] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a transition on an innerHTML-built node in a reused slot finishes")) {
        const set_ok = client.setContent(
            "<style>span { transition: opacity 0.2s } p span { opacity: 0 }</style>" ++
            "<p>abc</p><p>xyz</p>" ++
            "<script>" ++
            "  for (const p of document.querySelectorAll('p'))" ++
            "    p.innerHTML = p.textContent.replace(/./g, '<span>$&</span>');" ++
            "</script>",
        );
        const start_ok = set_ok && client.evalTrue(
            "(() => { for (const s of document.querySelectorAll('span')) s.style.opacity = '1'; return true; })()",
        );
        let ok = false;
        if (start_ok) {
            let i: u32 = 0;
            while (i < 20) : (i += 1) {
                if (client.evalTrue(
                    "(() => {" ++
                    "  const arr = [...document.querySelectorAll('span')].map((s) => getComputedStyle(s).opacity);" ++
                    "  return arr.length === 6 && arr.every((o) => o === '1');" ++
                    "})()",
                )) {
                    ok = true;
                    break;
                }
                sleepMs(100);
            }
        }
        checkCase(
            "e2e_transition_reused_node_slot",
            *passed,
            *failed,
            "a transition on an innerHTML-built node in a reused slot finishes",
            ok,
        );
    }

    std.debug.print("[e2e_transition_reused_node_slot] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
