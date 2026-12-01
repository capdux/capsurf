import { CdpClient, checkCase, shouldRunCase } from "./batch4_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_context_interface] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "2d-contexts-are-canvas-rendering-context-2d-instances")) {
        let ok = false;
        const html =
            "<canvas id=c width=4 height=4></canvas>" ++
            "<script>" ++
            "  (function () {" ++
            "    var canvas = document.getElementById(\"c\");" ++
            "    var ctx = canvas.getContext(\"2d\");" ++
            "    CanvasRenderingContext2D.prototype.__ksPatched = function () { return this.canvas.id; };" ++
            "    ctx.fillStyle = \"#ff0000\";" ++
            "    ctx.fillRect(0, 0, 4, 4);" ++
            "    var illegal = null;" ++
            "    try { CanvasRenderingContext2D.prototype.fillRect.call({}, 0, 0, 1, 1); }" ++
            "    catch (e) { illegal = e.constructor.name; }" ++
            "    var constructed = null;" ++
            "    try { new CanvasRenderingContext2D(); } catch (e) { constructed = e.constructor.name; }" ++
            "    globalThis.__ctxReport = {" ++
            "      isInstance: ctx instanceof CanvasRenderingContext2D," ++
            "      sameContext: canvas.getContext(\"2d\") === ctx," ++
            "      canvasBack: ctx.canvas === canvas," ++
            "      ownOnPrototype: Object.prototype.hasOwnProperty.call(CanvasRenderingContext2D.prototype, \"fillRect\")," ++
            "      notOwnOnInstance: !Object.prototype.hasOwnProperty.call(ctx, \"fillRect\")," ++
            "      patchReaches: ctx.__ksPatched()," ++
            "      fillStyle: ctx.fillStyle," ++
            "      pixel: Array.from(ctx.getImageData(1, 1, 1, 1).data)," ++
            "      illegal: illegal," ++
            "      constructed: constructed," ++
            "    };" ++
            "  })();" ++
            "</script>";

        if (client.setContent(html)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = globalThis.__ctxReport;" ++
                "  return !!r" ++
                "    && r.isInstance === true" ++
                "    && r.sameContext === true" ++
                "    && r.canvasBack === true" ++
                "    && r.ownOnPrototype === true" ++
                "    && r.notOwnOnInstance === true" ++
                "    && r.patchReaches === 'c'" ++
                "    && r.fillStyle === '#ff0000'" ++
                "    && JSON.stringify(r.pixel) === '[255,0,0,255]'" ++
                "    && r.illegal === 'TypeError'" ++
                "    && r.constructed === 'TypeError';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_canvas_context_interface",
            *passed,
            *failed,
            "2d-contexts-are-canvas-rendering-context-2d-instances",
            ok,
        );
    }

    std.debug.print(
        "[e2e_canvas_context_interface] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
