import { CdpClient, checkCase, shouldRunCase } from "./batch45_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_legacy_event_init] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "legacy init*Event methods follow the IDL")) {
        const set_ok = client.setContentDataUrl(
            "<script>" ++
            "  (function () {" ++
            "    var message = new MessageEvent(\"x\");" ++
            "    message.initMessageEvent(\"m\", true, false, 7, \"https://a.test\", \"id1\", null, []);" ++
            "    var storage = new StorageEvent(\"x\");" ++
            "    storage.initStorageEvent(\"s\", false, true, \"k\", null, \"new\", \"https://b.test\");" ++
            "    var composition = new CompositionEvent(\"x\");" ++
            "    composition.initCompositionEvent(\"c\", false, false, window, \"data\");" ++
            "    var text = new TextEvent(\"x\");" ++
            "    text.initTextEvent(\"t\");" ++
            "    var keyboard = new KeyboardEvent(\"x\", { repeat: true });" ++
            "    keyboard.initKeyboardEvent(\"k\", true, true, null, \"a\", 1, true, false, true, false);" ++
            "    var reinit = new Event(\"x\");" ++
            "    reinit.initEvent(null);" ++
            "    globalThis.__initReport = JSON.stringify({" ++
            "      types: [new Event(null).type, new Event(undefined).type, new Event(0).type, reinit.type]," ++
            "      message: [message.type, message.bubbles, message.data, message.origin, message.lastEventId, message.source, message.ports.length]," ++
            "      storage: [storage.type, storage.cancelable, storage.key, storage.oldValue, storage.newValue, storage.url, storage.storageArea]," ++
            "      composition: [composition.type, composition.view === window, composition.data]," ++
            "      text: [text.type, text.data]," ++
            "      keyboard: [keyboard.type, keyboard.key, keyboard.location, keyboard.ctrlKey, keyboard.altKey, keyboard.shiftKey, keyboard.metaKey, keyboard.repeat]," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__initReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r) === JSON.stringify({" ++
            "    types: ['null', 'undefined', '0', 'null']," ++
            "    message: ['m', true, 7, 'https://a.test', 'id1', null, 0]," ++
            "    storage: ['s', true, 'k', null, 'new', 'https://b.test', null]," ++
            "    composition: ['c', true, 'data']," ++
            "    text: ['t', 'undefined']," ++
            "    keyboard: ['k', 'a', 1, true, false, true, false, true]," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_event_init",
            *passed,
            *failed,
            "legacy init*Event methods follow the IDL",
            ok,
        );
    }

    std.debug.print("[e2e_legacy_event_init] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
