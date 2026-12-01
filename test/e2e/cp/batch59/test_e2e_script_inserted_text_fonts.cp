import { CdpClient, checkCase, shouldRunCase } from "./batch59_helpers";

const INSERTED_HTML: []const u8 =
    "<p id=en>Latin only in the markup.</p>" ++
    "<script>" ++
    "  en.insertAdjacentHTML(\"afterend\", \"<p lang=ar>هذا النطاق</p><p id=zh>该域名仅用于文档示例</p>\");" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_inserted_text_fonts] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "script-inserted Arabic and Chinese text loads its faces";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.setContent(INSERTED_HTML);
        if (ok) {
            ok = client.captureScreenshotOk();
        }
        if (ok) {
            const dump = client.send("Kitesurf.getFontFaces", "{}") catch "";
            defer if (dump.len > 0) alloc.free(dump);
            ok = std.mem.indexOf(u8, dump, "Noto Sans Arabic") != null &&
                std.mem.indexOf(u8, dump, "Noto Sans CJK") != null;
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const zh = document.getElementById('zh');" ++
                "  if (!zh) return false;" ++
                "  const range = document.createRange();" ++
                "  range.selectNodeContents(zh);" ++
                "  return range.getBoundingClientRect().width >= 150;" ++
                "})()",
            );
        }
        checkCase("e2e_script_inserted_text_fonts", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_script_inserted_text_fonts] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
