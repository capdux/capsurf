import { CdpClient, checkCase, shouldRunCase } from "./batch25_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_image_data_bigint] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "createimagedata-and-putimagedata-reject-bigint-dimensions")) {
        const set_ok = client.setContent(
            "<canvas id=c width=4 height=4></canvas>" ++
            "<script>" ++
            "  (function () {" ++
            "    var ctx = document.getElementById(\"c\").getContext(\"2d\");" ++
            "    function outcome(fn) {" ++
            "      try { fn(); return \"accepted\"; }" ++
            "      catch (e) { return e instanceof TypeError ? \"TypeError\" : String(e); }" ++
            "    }" ++
            "    globalThis.__bigintReport = JSON.stringify({" ++
            "      create: outcome(function () { ctx.createImageData(BigInt(1), 1); })," ++
            "      put: outcome(function () {" ++
            "        ctx.putImageData({ width: BigInt(1), height: 1, data: new Uint8ClampedArray(4) }, 0, 0);" ++
            "      })," ++
            "      number: outcome(function () { ctx.createImageData(1, 1); })," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__bigintReport || '{}');" ++
            "  return r.create === 'TypeError' && r.put === 'TypeError' && r.number === 'accepted';" ++
            "})()",
        );
        checkCase(
            "e2e_canvas_image_data_bigint",
            *passed,
            *failed,
            "createimagedata-and-putimagedata-reject-bigint-dimensions",
            ok,
        );
    }

    std.debug.print("[e2e_canvas_image_data_bigint] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
