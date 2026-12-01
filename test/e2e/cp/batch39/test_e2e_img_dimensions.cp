import { CdpClient, checkCase, shouldRunCase } from "./batch39_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/img-dimensions.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_img_dimensions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "img natural dimensions and width IDL follow the HTML rules";
    if (shouldRunCase(case_filter, case_name)) {
        const nav_ok = client.gotoLoad(FIXTURE, 30_000);
        const ready = nav_ok && client.waitForTrue(
            "typeof globalThis.__imgReport === 'string' && globalThis.__imgReport.length > 0",
            30_000,
        );
        const ok = ready && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__imgReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return r.svgDefault === true" ++
            "    && r.svgViewBoxRatio === true" ++
            "    && r.svgWidthPlusRatio === true" ++
            "    && r.svgBothAttrs === true" ++
            "    && r.rasterNatural === true" ++
            "    && r.rasterRenderedWidth === true" ++
            "    && r.rasterHiddenWidthFromAttr === true" ++
            "    && r.rasterHiddenWidthFromNatural === true" ++
            "    && r.blockImgNotStretched === true;" ++
            "})()",
        );
        checkCase("e2e_img_dimensions", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_img_dimensions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
