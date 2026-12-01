import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch30_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_referrer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "document.referrer is an empty string when no referrer was sent")) {
        const set_ok = client.setContent(
            "<script>globalThis.__classic = [typeof document.referrer, document.referrer];</script>" ++
            "<script type=\"module\">globalThis.__module = [typeof document.referrer, document.referrer];</script>",
        );
        let ready = false;
        if (set_ok) {
            let tries: usize = 0;
            while (tries < 50) : (tries += 1) {
                if (client.evalTrue("globalThis.__module !== undefined")) {
                    ready = true;
                    break;
                }
                sleepMs(20);
            }
        }
        const ok = set_ok && ready && client.evalTrue(
            "JSON.stringify(globalThis.__classic) === '[\"string\",\"\"]' && " ++
            "JSON.stringify(globalThis.__module) === '[\"string\",\"\"]'",
        );
        checkCase(
            "e2e_document_referrer",
            *passed,
            *failed,
            "document.referrer is an empty string when no referrer was sent",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "document.referrer reports the goto referer")) {
        const nav1 = client.navigateWithReferrer(
            "https://ks.invalid/__fixtures/navigation-landing.html",
            "https://www.google.com/",
        );
        const ok1 = nav1 && client.evalTrue("document.referrer === 'https://www.google.com/'");
        const nav2 = client.navigate("https://ks.invalid/__fixtures/navigation-landing.html");
        const ok2 = nav2 && client.evalTrue("document.referrer === ''");
        checkCase(
            "e2e_document_referrer",
            *passed,
            *failed,
            "document.referrer reports the goto referer",
            ok1 && ok2,
        );
    }

    std.debug.print("[e2e_document_referrer] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
