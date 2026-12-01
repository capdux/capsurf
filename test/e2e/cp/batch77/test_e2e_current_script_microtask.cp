import { CdpClient, checkCase, shouldRunCase } from "./batch77_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_current_script_microtask] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "classic-script microtasks still see document.currentScript")) {
        const nav_ok = client.navigate("http://127.0.0.1:8787/__fixtures/cs-microtask.html");
        const title_ok = nav_ok && client.waitForEvalTrue("document.title.startsWith('CSMICRO:')", 20_000);
        const ok = title_ok && client.evalTrue(
            "(() => {" ++
            "  const t = document.title;" ++
            "  if (!t.startsWith('CSMICRO:')) return false;" ++
            "  const out = JSON.parse(t.slice('CSMICRO:'.length));" ++
            "  return !!out.syncRead" ++
            "    && out.syncRead.src === '/__fixtures/cs-micro-a.js'" ++
            "    && out.syncRead.isScriptEl === true" ++
            "    && out.bSyncRead === '/__fixtures/cs-micro-b.js'" ++
            "    && !!out.microtaskRead" ++
            "    && out.microtaskRead.src === '/__fixtures/cs-micro-a.js'" ++
            "    && out.microtaskRead.isScriptEl === true" ++
            "    && !!out.deepRead" ++
            "    && out.deepRead.src === '/__fixtures/cs-micro-b.js'" ++
            "    && out.deepRead.isScriptEl === true" ++
            "    && out.macrotaskRead === null;" ++
            "})()",
        );
        checkCase(
            "e2e_current_script_microtask",
            *passed,
            *failed,
            "classic-script microtasks still see document.currentScript",
            ok,
        );
    }

    std.debug.print("[e2e_current_script_microtask] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
