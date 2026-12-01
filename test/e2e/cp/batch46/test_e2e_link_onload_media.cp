import { CdpClient, checkCase, shouldRunCase } from "./batch46_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_link_onload_media] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "stylesheet-link-onload-flips-media-and-the-sheet-applies")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/link-onload-media.html", 30000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const link = document.querySelector(\"link[rel~='stylesheet']\");" ++
            "  const hero = document.getElementById('hero');" ++
            "  if (!link || !hero) return false;" ++
            "  const cs = getComputedStyle(hero);" ++
            "  return link.media === 'all' && cs.color === 'rgb(184, 63, 69)' && cs.fontSize === '80px';" ++
            "})()",
        );
        checkCase(
            "e2e_link_onload_media",
            *passed,
            *failed,
            "stylesheet-link-onload-flips-media-and-the-sheet-applies",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "media-attr-mutation-re-scopes-an-installed-sheet-both-ways")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/link-media.html", 30000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('masthead');" ++
            "  const printLink = document.querySelector(\"link[media='print']\");" ++
            "  if (!el || !printLink) return false;" ++
            "  const before = getComputedStyle(el).display;" ++
            "  printLink.media = 'screen';" ++
            "  const after = getComputedStyle(el).display;" ++
            "  printLink.media = 'print';" ++
            "  const restored = getComputedStyle(el).display;" ++
            "  return before === 'block' && after === 'none' && restored === 'block';" ++
            "})()",
        );
        checkCase(
            "e2e_link_onload_media",
            *passed,
            *failed,
            "media-attr-mutation-re-scopes-an-installed-sheet-both-ways",
            ok,
        );
    }

    std.debug.print("[e2e_link_onload_media] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
