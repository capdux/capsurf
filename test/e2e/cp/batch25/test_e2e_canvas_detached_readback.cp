import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch25_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_detached_readback] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "detached-canvas-defers-queued-draws-until-explicit-readback")) {
        let ok = client.setContent(
            "<script>" ++
            "globalThis.detachedCanvas = document.createElement(\"canvas\");" ++
            "detachedCanvas.width = 2;" ++
            "detachedCanvas.height = 2;" ++
            "globalThis.detachedContext = detachedCanvas.getContext(\"2d\");" ++
            "detachedContext.fillStyle = \"red\";" ++
            "detachedContext.fillRect(0, 0, 2, 2);" ++
            "</script>",
        );

        if (ok) {
            let polled = false;
            let attempt: u32 = 0;
            while (attempt < 100) : (attempt += 1) {
                if (client.evalTrue(
                    "(() => {" ++
                    "  const ctx = Reflect.get(globalThis, 'detachedContext');" ++
                    "  if (typeof ctx !== 'object' || ctx === null) return false;" ++
                    "  const debug = Reflect.get(ctx, '__ksDbg');" ++
                    "  if (typeof debug !== 'object' || debug === null) return false;" ++
                    "  return Reflect.get(debug, 'last') === 'detached';" ++
                    "})()",
                )) {
                    polled = true;
                    break;
                }
                sleepMs(20);
            }

            ok = polled && client.evalTrue(
                "(() => {" ++
                "  const canvas = Reflect.get(globalThis, 'detachedCanvas');" ++
                "  if (!(canvas instanceof HTMLCanvasElement)) return false;" ++
                "  const ctx = canvas.getContext('2d');" ++
                "  if (!ctx) return false;" ++
                "  const debug = Reflect.get(ctx, '__ksDbg');" ++
                "  if (typeof debug !== 'object' || debug === null) return false;" ++
                "  const sentBefore = Reflect.get(debug, 'opsSent');" ++
                "  const pixel = Array.from(ctx.getImageData(1, 1, 1, 1).data);" ++
                "  const sentAfter = Reflect.get(debug, 'opsSent');" ++
                "  document.body.appendChild(canvas);" ++
                "  return sentBefore === 0" ++
                "    && typeof sentAfter === 'number' && sentAfter > 0" ++
                "    && pixel.length === 4" ++
                "    && pixel[0] === 255 && pixel[1] === 0 && pixel[2] === 0 && pixel[3] === 255" ++
                "    && canvas.isConnected === true;" ++
                "})()",
            );
        }

        checkCase(
            "e2e_canvas_detached_readback",
            *passed,
            *failed,
            "detached-canvas-defers-queued-draws-until-explicit-readback",
            ok,
        );
    }

    std.debug.print("[e2e_canvas_detached_readback] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
