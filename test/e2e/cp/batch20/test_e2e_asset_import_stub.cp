import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch20_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_asset_import_stub] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an asset import's url does not run as module code")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script type=\"module\">" ++
            "  import \"./style.css?*/document.title=1;/*\";" ++
            "  document.body.dataset.done = \"1\";" ++
            "</script>",
        );
        let done = false;
        if (set_ok) {
            let tries: usize = 0;
            while (tries < 100) : (tries += 1) {
                if (client.evalTrue("document.body.dataset.done === '1'")) {
                    done = true;
                    break;
                }
                sleepMs(20);
            }
        }
        const ok = done && client.evalTrue("document.title === 'start'");
        checkCase(
            "e2e_asset_import_stub",
            *passed,
            *failed,
            "an asset import's url does not run as module code",
            ok,
        );
    }

    std.debug.print("[e2e_asset_import_stub] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
