import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch33_helpers";

const MARKUP: []const u8 =
    "<script>" ++
    "  (async () => {" ++
    "    const reader = new FileReader();" ++
    "    const order = [];" ++
    "    const afterProgress = [];" ++
    "    const afterLoad = [];" ++
    "    reader.addEventListener(\"loadstart\", () => order.push(\"loadstart\"));" ++
    "    reader.addEventListener(\"progress\", (e) => {" ++
    "      order.push(\"progress\");" ++
    "      Promise.resolve().then(() => Promise.resolve()).then(() => {" ++
    "        afterProgress.push({ result: reader.result, readyState: reader.readyState, loaded: e.loaded });" ++
    "      });" ++
    "    });" ++
    "    reader.addEventListener(\"load\", () => {" ++
    "      order.push(\"load\");" ++
    "      Promise.resolve().then(() => Promise.resolve()).then(() => {" ++
    "        afterLoad.push({ resultSet: reader.result !== null, readyState: reader.readyState, seenLoadend: order.includes(\"loadend\") });" ++
    "      });" ++
    "    });" ++
    "    reader.addEventListener(\"loadend\", () => order.push(\"loadend\"));" ++
    "    reader.readAsText(new Blob([\"kitesurf\"]));" ++
    "    await new Promise((r) => reader.addEventListener(\"loadend\", r, { once: true }));" ++
    "    await new Promise((r) => setTimeout(r, 10));" ++
    "    window.__out = { order, afterProgress, afterLoad, finalResult: reader.result };" ++
    "  })();" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_filereader_event_tasks] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "FileReader fires load and loadend in later tasks than progress")) {
        let ok = false;
        if (client.setContent(MARKUP)) {
            let tries: usize = 0;
            while (tries < 200) : (tries += 1) {
                if (client.evalTrue("!!window.__out")) break;
                sleepMs(50);
            }
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = window.__out || null;" ++
                "  if (!r) return false;" ++
                "  return JSON.stringify(r.order) === JSON.stringify(['loadstart', 'progress', 'load', 'loadend'])" ++
                "    && JSON.stringify(r.afterProgress) === JSON.stringify([{ result: null, readyState: 1, loaded: 8 }])" ++
                "    && JSON.stringify(r.afterLoad) === JSON.stringify([{ resultSet: true, readyState: 2, seenLoadend: false }])" ++
                "    && r.finalResult === 'kitesurf';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_filereader_event_tasks",
            *passed,
            *failed,
            "FileReader fires load and loadend in later tasks than progress",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "FileReader reports an invalid Blob when DOMException is unavailable")) {
        const ok = client.evalTrue(
            "(async () => {" ++
            "  const originalDOMException = window.DOMException;" ++
            "  let readOutcome = null;" ++
            "  try {" ++
            "    const domExceptionUnset = Reflect.set(window, 'DOMException', undefined) && window.DOMException === undefined;" ++
            "    const reader = new FileReader();" ++
            "    const events = [];" ++
            "    const loadend = new Promise((resolve) => {" ++
            "      reader.addEventListener('error', () => events.push('error'));" ++
            "      reader.addEventListener('loadend', () => { events.push('loadend'); resolve(); }, { once: true });" ++
            "    });" ++
            "    let synchronousErrorType = null;" ++
            "    try { Reflect.apply(reader.readAsText, reader, [{}]); } catch (errObj) { synchronousErrorType = errObj instanceof Error ? errObj.name : String(errObj); }" ++
            "    if (synchronousErrorType === null) await loadend;" ++
            "    readOutcome = {" ++
            "      domExceptionUnset," ++
            "      synchronousErrorType," ++
            "      readyState: reader.readyState," ++
            "      doneState: FileReader.DONE," ++
            "      errorType: reader.error?.name ?? null," ++
            "      events," ++
            "    };" ++
            "  } finally {" ++
            "    Reflect.set(window, 'DOMException', originalDOMException);" ++
            "  }" ++
            "  if (readOutcome === null) return false;" ++
            "  const constructorRestored = window.DOMException === originalDOMException;" ++
            "  return readOutcome.domExceptionUnset === true" ++
            "    && readOutcome.synchronousErrorType === null" ++
            "    && readOutcome.readyState === readOutcome.doneState" ++
            "    && readOutcome.errorType === 'TypeError'" ++
            "    && JSON.stringify(readOutcome.events) === JSON.stringify(['error', 'loadend'])" ++
            "    && constructorRestored === true;" ++
            "})()",
        );
        checkCase(
            "e2e_filereader_event_tasks",
            *passed,
            *failed,
            "FileReader reports an invalid Blob when DOMException is unavailable",
            ok,
        );
    }

    std.debug.print("[e2e_filereader_event_tasks] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
