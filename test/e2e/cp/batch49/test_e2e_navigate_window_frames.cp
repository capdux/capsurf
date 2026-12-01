import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch49_helpers";

const NEXT: []const u8 = "https://ks-other.invalid/__fixtures/slow-document.html?ms=2000";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigate_window_frames] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an iframe the outgoing document adds during a navigate is not a frame of the next one")) {
        const set_ok = client.setContent(
            "<!doctype html><title>outgoing</title><script>" ++
            "  setTimeout(() => {" ++
            "    location.href = \"https://ks-other.invalid/__fixtures/slow-document.html?ms=2000\";" ++
            "    setTimeout(() => {" ++
            "      const f = document.createElement(\"iframe\");" ++
            "      f.src = \"https://ks.invalid/__fixtures/lifecycle.html\";" ++
            "      document.body.appendChild(f);" ++
            "    }, 300);" ++
            "  }, 500);" ++
            "</script>",
        );
        const page_ok = set_ok && client.sendOk("Page.enable", "{}");
        client.clearEvents();
        const url_ok = page_ok && client.waitForTrue(
            "location.href === 'https://ks-other.invalid/__fixtures/slow-document.html?ms=2000'",
            15_000,
        );
        const title_ok = url_ok && client.waitForTrue("document.title === 'Slow document'", 15_000);

        let tree_ok = false;
        if (title_ok) {
            if (tree_res := client.send("Page.getFrameTree", "{}") catch null) {
                defer alloc.free(tree_res);
                const frame_url = extractJsonString(tree_res, "url") orelse "";
                const no_children = std.mem.indexOf(u8, tree_res, "\"childFrames\":[{") == null;
                const no_attached = !client.hasEventMethod("Page.frameAttached");
                tree_ok = std.mem.eql(u8, frame_url, NEXT) && no_children && no_attached;
            }
        }
        checkCase(
            "e2e_navigate_window_frames",
            *passed,
            *failed,
            "an iframe the outgoing document adds during a navigate is not a frame of the next one",
            tree_ok,
        );
    }

    std.debug.print("[e2e_navigate_window_frames] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
