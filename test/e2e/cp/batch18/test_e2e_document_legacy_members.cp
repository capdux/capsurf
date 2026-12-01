import { CdpClient, checkCase, shouldRunCase } from "./batch18_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_legacy_members] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the-live-document-has-the-legacy-document-members")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    document.designMode = 'on';" ++
            "    globalThis.__docReport = {" ++
            "      designMode: document.designMode," ++
            "      lastModified: /^\\d\\d\\/\\d\\d\\/\\d\\d\\d\\d \\d\\d:\\d\\d:\\d\\d$/.test(document.lastModified)," ++
            "      fullscreen: [document.fullscreenEnabled, document.fullscreenElement, document.exitFullscreen() instanceof Promise]," ++
            "      legacy: [typeof document.clear, document.clear(), document.captureEvents(), document.releaseEvents()]," ++
            "      all: typeof document.all" ++
            "    };" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__docReport;" ++
            "  if (!r) return false;" ++
            "  return r.designMode === 'off'" ++
            "    && r.lastModified === true" ++
            "    && r.fullscreen[0] === false" ++
            "    && r.fullscreen[1] === null" ++
            "    && r.fullscreen[2] === true" ++
            "    && r.legacy[0] === 'function'" ++
            "    && r.legacy[1] === undefined" ++
            "    && r.legacy[2] === undefined" ++
            "    && r.legacy[3] === undefined" ++
            "    && r.all === 'undefined';" ++
            "})()",
        );
        if (!ok) {
            if (dbg := client.evaluate("JSON.stringify(globalThis.__docReport)") catch null) {
                defer alloc.free(dbg);
                std.debug.print("[e2e_document_legacy_members] diag: {s}\n", .{dbg});
            }
        }
        checkCase(
            "e2e_document_legacy_members",
            *passed,
            *failed,
            "the-live-document-has-the-legacy-document-members",
            ok,
        );
    }

    std.debug.print("[e2e_document_legacy_members] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
