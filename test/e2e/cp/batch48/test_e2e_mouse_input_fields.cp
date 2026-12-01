import { CdpClient, checkCase, shouldRunCase } from "./batch48_helpers";

const PAGE: []const u8 =
    "<!doctype html><body style=\"margin:0;height:500px\">" ++
    "<script>" ++
    "window.events = [];" ++
    "for (const type of ['mousedown', 'mouseup', 'mousemove']) {" ++
    "  document.addEventListener(type, event => window.events.push({" ++
    "    type: event.type, x: event.clientX, y: event.clientY," ++
    "    buttons: event.buttons, movement: [event.movementX, event.movementY]" ++
    "  }));" ++
    "}" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_mouse_input_fields] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "cdp-mouse-payloads-preserve-named-buttons-and-explicit-bitmaps")) {
        const set_ok = client.setContent(PAGE);
        const disp_ok = set_ok &&
            client.dispatchMouse("{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mouseMoved\",\"x\":40,\"y\":20,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mouseReleased\",\"x\":40,\"y\":20,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mousePressed\",\"x\":40,\"y\":20,\"button\":\"right\",\"buttons\":1}") &&
            client.dispatchMouse("{\"type\":\"mouseReleased\",\"x\":40,\"y\":20,\"button\":\"right\",\"buttons\":3}");

        const ok = disp_ok && client.evalTrue(
            "JSON.stringify(window.events.map((e) => [e.type, e.buttons])) === " ++
            "JSON.stringify([['mousedown', 1], ['mousemove', 1], ['mouseup', 0], ['mousedown', 3], ['mouseup', 1]])",
        );
        checkCase(
            "e2e_mouse_input_fields",
            *passed,
            *failed,
            "cdp-mouse-payloads-preserve-named-buttons-and-explicit-bitmaps",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "named-button-drag-moves-coalesce-and-flush-the-latest-position-before-release")) {
        const set_ok = client.resetTarget() && client.setContent(PAGE);
        let disp_ok = set_ok &&
            client.dispatchMouse("{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}");

        let i: i64 = 1;
        while (disp_ok && i <= 48) : (i += 1) {
            let buf: [128]u8 = undefined;
            const params = std.fmt.bufPrint(
                &buf,
                "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":15,\"button\":\"left\"}}",
                .{20 + i},
            ) catch "";
            disp_ok = params.len > 0 && client.dispatchMouse(params);
        }
        if (disp_ok) {
            disp_ok = client.dispatchMouse("{\"type\":\"mouseReleased\",\"x\":68,\"y\":15,\"button\":\"left\"}");
        }

        const ok = disp_ok && client.evalTrue(
            "(() => {" ++
            "  const events = window.events.map(({ type, x, y, buttons }) => ({ type, x, y, buttons }));" ++
            "  const moves = events.filter(({ type }) => type === 'mousemove');" ++
            "  return moves.length < 48 &&" ++
            "    JSON.stringify(moves.at(-1)) === JSON.stringify({ type: 'mousemove', x: 68, y: 15, buttons: 1 }) &&" ++
            "    JSON.stringify(events.at(-1)) === JSON.stringify({ type: 'mouseup', x: 68, y: 15, buttons: 0 });" ++
            "})()",
        );
        checkCase(
            "e2e_mouse_input_fields",
            *passed,
            *failed,
            "named-button-drag-moves-coalesce-and-flush-the-latest-position-before-release",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "explicit-held-button-bitmaps-keep-every-drag-move")) {
        const set_ok = client.resetTarget() && client.setContent(PAGE);
        let disp_ok = set_ok &&
            client.dispatchMouse("{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\",\"buttons\":1}");

        let i: i64 = 1;
        while (disp_ok && i <= 8) : (i += 1) {
            let buf: [128]u8 = undefined;
            const params = std.fmt.bufPrint(
                &buf,
                "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":15,\"button\":\"left\",\"buttons\":1}}",
                .{20 + i},
            ) catch "";
            disp_ok = params.len > 0 && client.dispatchMouse(params);
        }
        if (disp_ok) {
            disp_ok = client.dispatchMouse("{\"type\":\"mouseReleased\",\"x\":28,\"y\":15,\"button\":\"left\",\"buttons\":1}");
        }

        const ok = disp_ok && client.evalTrue(
            "window.events.filter(({ type }) => type === 'mousemove').length === 8",
        );
        checkCase(
            "e2e_mouse_input_fields",
            *passed,
            *failed,
            "explicit-held-button-bitmaps-keep-every-drag-move",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "mouse-movement-is-relative-to-the-last-delivered-position")) {
        const set_ok = client.resetTarget() && client.setContent(PAGE);
        const ctor_ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const empty = new MouseEvent('mousemove');" ++
            "  const initialized = new MouseEvent('mousemove', { movementX: 7, movementY: -3 });" ++
            "  return JSON.stringify([[empty.movementX, empty.movementY], [initialized.movementX, initialized.movementY]]) === " ++
            "    JSON.stringify([[0, 0], [7, -3]]);" ++
            "})()",
        );

        const disp_ok = ctor_ok &&
            client.dispatchMouse("{\"type\":\"mouseMoved\",\"x\":10,\"y\":10}") &&
            client.dispatchMouse("{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mouseMoved\",\"x\":40,\"y\":20,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mouseReleased\",\"x\":50,\"y\":30,\"button\":\"left\"}") &&
            client.dispatchMouse("{\"type\":\"mouseMoved\",\"x\":60,\"y\":35}");

        const wait_ok = disp_ok && client.waitForTrue("window.events.at(-1)?.x === 60", 5_000);
        const ok = wait_ok && client.evalTrue(
            "JSON.stringify(window.events.map((e) => e.movement)) === " ++
            "JSON.stringify([[0, 0], [0, 0], [20, 5], [0, 0], [10, 5]])",
        );
        checkCase(
            "e2e_mouse_input_fields",
            *passed,
            *failed,
            "mouse-movement-is-relative-to-the-last-delivered-position",
            ok,
        );
    }

    std.debug.print("[e2e_mouse_input_fields] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
