import { CdpClient, checkCase, shouldRunCase } from "./batch32_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_event_target_instance_listeners] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "non-node EventTargets keep per-instance listeners")) {
        const markup =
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

        const set_ok = client.setContent(markup);
        const ready_ok = set_ok && client.evalTrue(
            "new Promise((resolve) => {" ++
            "  const deadline = Date.now() + 10000;" ++
            "  const tick = () => {" ++
            "    if (window.__out) return resolve(true);" ++
            "    if (Date.now() > deadline) return resolve(false);" ++
            "    setTimeout(tick, 10);" ++
            "  };" ++
            "  tick();" ++
            "})",
        );

        const ok = ready_ok && client.evalTrue(
            "(() => {" ++
            "  const r = window.__out;" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r.bareAfterB) === JSON.stringify({ hitsA: 0, hitsB: 1 })" ++
            "    && JSON.stringify(r.bareAfterA) === JSON.stringify({ hitsA: 1, hitsB: 1, targetOk: true, thisOk: true })" ++
            "    && r.bareHitsAfterNoopRemove === 2" ++
            "    && JSON.stringify(r.fileReader.seen) === JSON.stringify([\"loadstart\", \"loadend\", \"loadstart\", \"loadend\"])" ++
            "    && r.fileReader.resultDuringLoadstart === null" ++
            "    && r.fileReader.resultDuringSecondLoadstart === null" ++
            "    && r.fileReader.othersDone === true;" ++
            "})()",
        );

        checkCase(
            "e2e_event_target_instance_listeners",
            *passed,
            *failed,
            "non-node EventTargets keep per-instance listeners",
            ok,
        );
    }

    std.debug.print(
        "[e2e_event_target_instance_listeners] Summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
