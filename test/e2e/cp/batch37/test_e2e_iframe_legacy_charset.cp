import {
    CdpClient,
    checkCase,
    shouldRunCase,
} from "./batch37_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_legacy_charset] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "a same-origin euc-kr iframe decodes per its Content-Type charset";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (client.navigate("https://ks.invalid/__fixtures/iframe-euckr-host.html")) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const f = document.querySelector('iframe[name=\"euckr\"]');" ++
                "  const d = f ? f.contentDocument : null;" ++
                "  const el = d ? d.getElementById('k') : null;" ++
                "  return (el ? el.textContent : null) === '한국어';" ++
                "})()",
            );
        }
        checkCase("e2e_iframe_legacy_charset", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_iframe_legacy_charset] passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}
