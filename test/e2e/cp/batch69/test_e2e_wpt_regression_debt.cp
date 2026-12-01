import { CdpClient, checkCase, shouldRunCase } from "./batch69_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_wpt_regression_debt] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "DOM regression fixes preserve observable browser behavior")) {
        const set_ok = client.setContent("<div id=parent><i></i><b></b><u></u></div>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const mathAnchor = document.createElementNS('http://www.w3.org/1998/Math/MathML', 'a');" ++
            "  const parent = document.getElementById('parent');" ++
            "  const kept = parent.children[1];" ++
            "  const recordsPromise = new Promise((resolve) => {" ++
            "    new MutationObserver((records) => resolve(records.map((record) => ({" ++
            "      added: [...record.addedNodes].map((node) => node.localName)," ++
            "      removed: [...record.removedNodes].map((node) => node.localName)" ++
            "    })))).observe(parent, { childList: true });" ++
            "  });" ++
            "  parent.replaceChildren(kept);" ++
            "  const records = await recordsPromise;" ++
            "  const fragmentParent = document.createElement('div');" ++
            "  const fragment = document.createDocumentFragment();" ++
            "  fragment.append(document.createElement('em'), document.createElement('strong'));" ++
            "  const fragmentRecords = [];" ++
            "  new MutationObserver((entries) => fragmentRecords.push(...entries)).observe(fragmentParent, { childList: true });" ++
            "  fragmentParent.replaceChildren(fragment);" ++
            "  await Promise.resolve();" ++
            "  const emptyParent = document.createElement('div');" ++
            "  let emptyRecords = 0;" ++
            "  new MutationObserver((entries) => { emptyRecords += entries.length; }).observe(emptyParent, { childList: true });" ++
            "  emptyParent.replaceChildren();" ++
            "  await Promise.resolve();" ++
            "  const firstDoc = document.implementation.createHTMLDocument('first');" ++
            "  const secondDoc = document.implementation.createHTMLDocument('second');" ++
            "  const forward = firstDoc.compareDocumentPosition(secondDoc);" ++
            "  const reverse = secondDoc.compareDocumentPosition(firstDoc);" ++
            "  const progressResult = await new Promise((resolve, reject) => {" ++
            "    const reader = new FileReader();" ++
            "    let duringProgress = 'unset';" ++
            "    reader.onprogress = () => { duringProgress = reader.result; };" ++
            "    reader.onerror = () => reject(reader.error);" ++
            "    reader.onloadend = () => resolve({ duringProgress, finalResult: reader.result });" ++
            "    reader.readAsText(new Blob(['done']));" ++
            "  });" ++
            "  const progressAbort = await new Promise((resolve) => {" ++
            "    const reader = new FileReader();" ++
            "    reader.onprogress = () => reader.abort();" ++
            "    reader.onabort = () => resolve({ event: 'abort', result: reader.result, readyState: reader.readyState });" ++
            "    reader.onload = () => resolve({ event: 'load' });" ++
            "    reader.readAsText(new Blob(['stop']));" ++
            "  });" ++
            "  const fragmentAdded = fragmentRecords[0].addedNodes.map((node) => node.localName);" ++
            "  return (mathAnchor.relList ? mathAnchor.relList.constructor.name : undefined) === 'DOMTokenList'" ++
            "    && JSON.stringify(records) === JSON.stringify([{ added: ['b'], removed: ['i', 'b', 'u'] }])" ++
            "    && JSON.stringify(fragmentAdded) === JSON.stringify(['em', 'strong'])" ++
            "    && emptyRecords === 0" ++
            "    && forward === 37 && reverse === 35 && firstDoc.compareDocumentPosition(secondDoc) === 37" ++
            "    && progressResult.duringProgress === null && progressResult.finalResult === 'done'" ++
            "    && progressAbort.event === 'abort' && progressAbort.result === null && progressAbort.readyState === 2;" ++
            "})()",
        );
        checkCase(
            "e2e_wpt_regression_debt",
            *passed,
            *failed,
            "DOM regression fixes preserve observable browser behavior",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "deriveBits rejects non-finite lengths before workerd coercion")) {
        const set_ok = client.setContent("<title>crypto</title>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const errorName = (length) => crypto.subtle" ++
            "    .deriveBits({}, {}, length)" ++
            "    .then(() => 'resolved', (error) => error.name);" ++
            "  const res = await Promise.all([" ++
            "    errorName(NaN)," ++
            "    errorName(Infinity)," ++
            "    errorName(-Infinity)," ++
            "    errorName('Infinity')," ++
            "    errorName({ valueOf: () => Infinity })," ++
            "    errorName(8n)" ++
            "  ]);" ++
            "  return JSON.stringify(res) === JSON.stringify(['TypeError', 'TypeError', 'TypeError', 'TypeError', 'TypeError', 'TypeError']);" ++
            "})()",
        );
        checkCase(
            "e2e_wpt_regression_debt",
            *passed,
            *failed,
            "deriveBits rejects non-finite lengths before workerd coercion",
            ok,
        );
    }

    std.debug.print("[e2e_wpt_regression_debt] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
