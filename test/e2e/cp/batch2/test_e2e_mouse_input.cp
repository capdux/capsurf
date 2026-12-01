import { CdpClient, checkCase, shouldRunCase } from "./batch2_helpers";

const MOUSE_PAGE =
    "<!doctype html><body style=\"margin:0;height:500px\">" ++
    "<script>" ++
    "window.events = [];" ++
    "for (const type of [\"mousedown\", \"mouseup\", \"mousemove\"]) {" ++
    "  document.addEventListener(type, event => window.events.push({" ++
    "    type: event.type, x: event.clientX, y: event.clientY," ++
    "    buttons: event.buttons, movement: [event.movementX, event.movementY]" ++
    "  }));" ++
    "}" ++
    "</script>";

fn sendMouse(client: *CdpClient, payload: []const u8): bool {
    const res = client.send("Input.dispatchMouseEvent", payload) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_mouse_input] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: CDP mouse payloads preserve named buttons and explicit bitmaps
    if (shouldRunCase(case_filter, "cdp-mouse-named-buttons-and-bitmaps")) {
        let ok1 = false;
        if (client.setContent(MOUSE_PAGE)) {
            let sent = true;
            sent = sent && sendMouse(*client, "{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseMoved\",\"x\":40,\"y\":20,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseReleased\",\"x\":40,\"y\":20,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mousePressed\",\"x\":40,\"y\":20,\"button\":\"right\",\"buttons\":1}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseReleased\",\"x\":40,\"y\":20,\"button\":\"right\",\"buttons\":3}");
            if (sent) {
                ok1 = client.evalTrue(
                    "JSON.stringify(window.events.map(e => [e.type, e.buttons])) === " ++
                    "'[[\"mousedown\",1],[\"mousemove\",1],[\"mouseup\",0],[\"mousedown\",3],[\"mouseup\",1]]'",
                );
            }
        }
        checkCase("e2e_mouse_input", *passed, *failed, "cdp-mouse-named-buttons-and-bitmaps", ok1);
    }

    // Case 2: named-button drag moves coalesce and flush the latest position before release
    if (shouldRunCase(case_filter, "named-button-drag-coalescing")) {
        let ok2 = false;
        if (client.setContent(MOUSE_PAGE)) {
            let sent = sendMouse(*client, "{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}");
            let i: i32 = 1;
            let buf: [128]u8 = undefined;
            while (i <= 48) : (i += 1) {
                const payload = std.fmt.bufPrint(
                    &buf,
                    "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":15,\"button\":\"left\"}}",
                    .{20 + i},
                ) catch "";
                sent = sent && sendMouse(*client, payload);
            }
            sent = sent && sendMouse(*client, "{\"type\":\"mouseReleased\",\"x\":68,\"y\":15,\"button\":\"left\"}");
            if (sent) {
                ok2 = client.evalTrue(
                    "(() => {" ++
                    "  const ev = window.events.map(({type,x,y,buttons}) => ({type,x,y,buttons}));" ++
                    "  const moves = ev.filter(e => e.type === 'mousemove');" ++
                    "  const lastMove = moves[moves.length - 1];" ++
                    "  const lastEv = ev[ev.length - 1];" ++
                    "  return moves.length < 48" ++
                    "    && JSON.stringify(lastMove) === '{\"type\":\"mousemove\",\"x\":68,\"y\":15,\"buttons\":1}'" ++
                    "    && JSON.stringify(lastEv) === '{\"type\":\"mouseup\",\"x\":68,\"y\":15,\"buttons\":0}';" ++
                    "})()",
                );
            }
        }
        checkCase("e2e_mouse_input", *passed, *failed, "named-button-drag-coalescing", ok2);
    }

    // Case 3: explicit held-button bitmaps keep every drag move
    if (shouldRunCase(case_filter, "explicit-held-button-bitmaps-keep-all-moves")) {
        let ok3 = false;
        if (client.setContent(MOUSE_PAGE)) {
            let sent = sendMouse(*client, "{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\",\"buttons\":1}");
            let i: i32 = 1;
            let buf: [128]u8 = undefined;
            while (i <= 8) : (i += 1) {
                const payload = std.fmt.bufPrint(
                    &buf,
                    "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":15,\"button\":\"left\",\"buttons\":1}}",
                    .{20 + i},
                ) catch "";
                sent = sent && sendMouse(*client, payload);
            }
            sent = sent && sendMouse(*client, "{\"type\":\"mouseReleased\",\"x\":28,\"y\":15,\"button\":\"left\",\"buttons\":1}");
            if (sent) {
                ok3 = client.evalTrue(
                    "window.events.filter(e => e.type === 'mousemove').length === 8",
                );
            }
        }
        checkCase("e2e_mouse_input", *passed, *failed, "explicit-held-button-bitmaps-keep-all-moves", ok3);
    }

    // Case 4: mouse movement is relative to the last delivered position
    if (shouldRunCase(case_filter, "mouse-movement-relative-to-last-delivered")) {
        let ok4 = false;
        if (client.setContent(MOUSE_PAGE)) {
            const ctor_ok = client.evalTrue(
                "(() => {" ++
                "  const empty = new MouseEvent('mousemove');" ++
                "  const init = new MouseEvent('mousemove', { movementX: 7, movementY: -3 });" ++
                "  return empty.movementX === 0 && empty.movementY === 0 && init.movementX === 7 && init.movementY === -3;" ++
                "})()",
            );
            let sent = true;
            sent = sent && sendMouse(*client, "{\"type\":\"mouseMoved\",\"x\":10,\"y\":10}");
            sent = sent && sendMouse(*client, "{\"type\":\"mousePressed\",\"x\":20,\"y\":15,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseMoved\",\"x\":40,\"y\":20,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseReleased\",\"x\":50,\"y\":30,\"button\":\"left\"}");
            sent = sent && sendMouse(*client, "{\"type\":\"mouseMoved\",\"x\":60,\"y\":35}");
            if (ctor_ok && sent) {
                ok4 = client.evalTrue(
                    "JSON.stringify(window.events.map(e => e.movement)) === '[[0,0],[0,0],[20,5],[0,0],[10,5]]'",
                );
            }
        }
        checkCase("e2e_mouse_input", *passed, *failed, "mouse-movement-relative-to-last-delivered", ok4);
    }

    std.debug.print("[e2e_mouse_input] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
