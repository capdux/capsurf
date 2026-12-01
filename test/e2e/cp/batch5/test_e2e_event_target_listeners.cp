import { CdpClient, checkCase, shouldRunCase } from "./batch5_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_event_target_listeners] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: non-node EventTargets keep per-instance listeners
    if (shouldRunCase(case_filter, "event-target-instance-listeners")) {
        let ok1 = false;
        const html1 =
            "<script>" ++
            "  const out = {};" ++
            "  {" ++
            "    const a = new EventTarget(), b = new EventTarget();" ++
            "    let hitsA = 0, hitsB = 0, targetOk = false, thisOk = false;" ++
            "    a.addEventListener(\"x\", function (e) { hitsA++; targetOk = e.target === a && e.currentTarget === a; thisOk = this === a; });" ++
            "    b.addEventListener(\"x\", () => { hitsB++; });" ++
            "    b.dispatchEvent(new Event(\"x\"));" ++
            "    out.bareAfterB = { hitsA, hitsB };" ++
            "    a.dispatchEvent(new Event(\"x\"));" ++
            "    out.bareAfterA = { hitsA, hitsB, targetOk, thisOk };" ++
            "    a.removeEventListener(\"x\", () => {});" ++
            "    a.dispatchEvent(new Event(\"x\"));" ++
            "    out.bareHitsAfterNoopRemove = hitsA;" ++
            "  }" ++
            "  (async () => {" ++
            "    const blob = new Blob([\"kitesurf\"]);" ++
            "    const others = [\"readAsText\", \"readAsDataURL\", \"readAsArrayBuffer\", \"readAsBinaryString\"].map((m) => {" ++
            "      const r = new FileReader(); r[m](blob); return r;" ++
            "    });" ++
            "    const reader = new FileReader();" ++
            "    const seen = [];" ++
            "    let waitingFor = null;" ++
            "    const handler = (e) => {" ++
            "      seen.push((waitingFor ? \"\" : \"STRAY:\") + e.type);" ++
            "      if (waitingFor && waitingFor.type === e.type) { const res = waitingFor.resolve; waitingFor = null; res(); }" ++
            "    };" ++
            "    reader.addEventListener(\"loadstart\", handler);" ++
            "    reader.addEventListener(\"loadend\", handler);" ++
            "    const waitFor = (type) => new Promise((resolve) => { waitingFor = { type, resolve }; });" ++
            "    reader.readAsArrayBuffer(blob);" ++
            "    await waitFor(\"loadstart\");" ++
            "    const resultDuringLoadstart = reader.result;" ++
            "    await waitFor(\"loadend\");" ++
            "    reader.readAsArrayBuffer(blob);" ++
            "    await waitFor(\"loadstart\");" ++
            "    const resultDuringSecondLoadstart = reader.result;" ++
            "    await waitFor(\"loadend\");" ++
            "    await new Promise((r) => setTimeout(r, 30));" ++
            "    out.fileReader = { seen, resultDuringLoadstart, resultDuringSecondLoadstart, othersDone: others.every((r) => r.readyState === 2) };" ++
            "    window.__out = out;" ++
            "  })();" ++
            "</script>";

        if (client.setContent(html1)) {
            ok1 = client.evalTrue(
                "(async () => {" ++
                "  const deadline = Date.now() + 10000;" ++
                "  while (!window.__out && Date.now() < deadline) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  const r = window.__out;" ++
                "  if (!r) return false;" ++
                "  return r.bareAfterB.hitsA === 0 && r.bareAfterB.hitsB === 1" ++
                "    && r.bareAfterA.hitsA === 1 && r.bareAfterA.hitsB === 1" ++
                "    && r.bareAfterA.targetOk === true && r.bareAfterA.thisOk === true" ++
                "    && r.bareHitsAfterNoopRemove === 2" ++
                "    && JSON.stringify(r.fileReader.seen) === '[\"loadstart\",\"loadend\",\"loadstart\",\"loadend\"]'" ++
                "    && r.fileReader.resultDuringLoadstart === null" ++
                "    && r.fileReader.resultDuringSecondLoadstart === null" ++
                "    && r.fileReader.othersDone === true;" ++
                "})()",
            );
        }
        checkCase("e2e_event_target_listeners", *passed, *failed, "event-target-instance-listeners", ok1);
    }

    std.debug.print("[e2e_event_target_listeners] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
