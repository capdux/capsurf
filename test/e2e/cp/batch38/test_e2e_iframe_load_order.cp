import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch38_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_load_order] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a same-origin iframe's contentDocument is live in the page's load handler")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-load-order.html", 30_000);
        const ok = nav_ok && client.evalTrue("window.__atLoad === 'Child heading'");
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "a same-origin iframe's contentDocument is live in the page's load handler",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "same-origin iframes load concurrent HTML Blob URLs in order")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        let ok = false;
        if (nav_ok) {
            const r1 = client.evaluate(
                "(() => {" ++
                "  window.__blobLoads = [];" ++
                "  for (let index = 0; index < 8; index++) {" ++
                "    const frame = document.createElement('iframe');" ++
                "    frame.id = `blob-frame-${index}`;" ++
                "    const url = URL.createObjectURL(" ++
                "      new Blob([`<!doctype html><p id=blob-child>blob child ${index}</p>`], { type: 'text/html' })" ++
                "    );" ++
                "    frame.onload = () => {" ++
                "      window.__blobLoads[index] = frame.contentDocument?.getElementById('blob-child')?.textContent ?? '';" ++
                "      URL.revokeObjectURL(url);" ++
                "    };" ++
                "    frame.src = url;" ++
                "    document.body.appendChild(frame);" ++
                "  }" ++
                "  return true;" ++
                "})()",
            ) catch "";
            if (r1.len > 0) alloc.free(r1);

            const ready1 = client.waitForTrue(
                "(() => { const l = window.__blobLoads; return !!l && l.length === 8 && l.filter(Boolean).length === 8; })()",
                5_000,
            );
            const eq1 = ready1 && client.evalTrue(
                "JSON.stringify(window.__blobLoads) === JSON.stringify(Array.from({ length: 8 }, (_, i) => `blob child ${i}`))",
            );

            if (eq1) {
                const r2 = client.evaluate(
                    "(() => {" ++
                    "  window.__blobSecondLoads = [];" ++
                    "  for (let index = 0; index < 8; index++) {" ++
                    "    const frame = document.getElementById(`blob-frame-${index}`);" ++
                    "    const url = URL.createObjectURL(" ++
                    "      new Blob([`<!doctype html><p>blob child ${index} again</p>`], { type: 'text/html' })" ++
                    "    );" ++
                    "    frame.onload = () => {" ++
                    "      window.__blobSecondLoads[index] = frame.contentDocument?.body?.textContent ?? '';" ++
                    "      URL.revokeObjectURL(url);" ++
                    "    };" ++
                    "    frame.src = url;" ++
                    "  }" ++
                    "  return true;" ++
                    "})()",
                ) catch "";
                if (r2.len > 0) alloc.free(r2);

                const ready2 = client.waitForTrue(
                    "(() => { const l = window.__blobSecondLoads; return !!l && l.length === 8 && l.filter(Boolean).length === 8; })()",
                    5_000,
                );
                ok = ready2 && client.evalTrue(
                    "JSON.stringify(window.__blobSecondLoads) === JSON.stringify(Array.from({ length: 8 }, (_, i) => `blob child ${i} again`))",
                );
            }
        }
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "same-origin iframes load concurrent HTML Blob URLs in order",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a Blob navigation after insertion follows the about:blank load")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        let ok = false;
        if (nav_ok) {
            const setup_ok = client.evalTrue(
                "(() => {" ++
                "  const frame = document.createElement('iframe');" ++
                "  const loads = [];" ++
                "  frame.onload = () => { loads.push(frame.contentDocument?.body?.textContent ?? ''); };" ++
                "  document.body.appendChild(frame);" ++
                "  const blobUrl = URL.createObjectURL(new Blob(['<p>blob child</p>'], { type: 'text/html' }));" ++
                "  window.__blobRaceLoads = loads;" ++
                "  window.__blobRaceUrl = blobUrl;" ++
                "  frame.src = blobUrl;" ++
                "  return true;" ++
                "})()",
            );
            if (setup_ok) {
                const ready = client.waitForTrue(
                    "window.__blobRaceLoads?.includes('blob child') === true",
                    5_000,
                );
                ok = ready && client.evalTrue(
                    "JSON.stringify(window.__blobRaceLoads) === '[\"\",\"blob child\"]'",
                );
                const cleanup = client.evaluate(
                    "(() => { if (window.__blobRaceUrl) URL.revokeObjectURL(window.__blobRaceUrl); return true; })()",
                ) catch "";
                if (cleanup.len > 0) alloc.free(cleanup);
            }
        }
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "a Blob navigation after insertion follows the about:blank load",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a same-origin iframe can load successive HTML Blob documents")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const frame = document.createElement('iframe');" ++
            "  const results = [];" ++
            "  for (const marker of ['first', 'second']) {" ++
            "    const blob = new Blob([`<p id=marker>${marker}</p>`], { type: 'text/html' });" ++
            "    const url = URL.createObjectURL(blob);" ++
            "    const loadedDocument = new Promise((resolve, reject) => {" ++
            "      frame.onload = () => {" ++
            "        const child = frame.contentDocument;" ++
            "        if (child) resolve(child);" ++
            "        else reject(new Error('Blob iframe committed without a document'));" ++
            "      };" ++
            "      frame.src = url;" ++
            "      if (frame.parentNode === null) document.body.appendChild(frame);" ++
            "    });" ++
            "    try {" ++
            "      const child = await loadedDocument;" ++
            "      const body = child.body;" ++
            "      if (!body) throw new Error('Blob iframe document is missing body');" ++
            "      body.appendChild(child.createTextNode('left'));" ++
            "      body.appendChild(child.createTextNode(''));" ++
            "      body.appendChild(child.createTextNode('right'));" ++
            "      child.normalize();" ++
            "      const textNodes = Array.from(body.childNodes).filter((node) => node.nodeType === 3);" ++
            "      results.push({" ++
            "        marker: child.getElementById('marker')?.textContent ?? ''," ++
            "        normalizedText: String(textNodes[textNodes.length - 1]?.nodeValue ?? '').slice(-9)," ++
            "      });" ++
            "    } finally {" ++
            "      URL.revokeObjectURL(url);" ++
            "    }" ++
            "  }" ++
            "  return JSON.stringify(results) === JSON.stringify([" ++
            "    { marker: 'first', normalizedText: 'leftright' }," ++
            "    { marker: 'second', normalizedText: 'leftright' }" ++
            "  ]);" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "a same-origin iframe can load successive HTML Blob documents",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an empty HTML Blob navigation replaces the about:blank document")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const frame = document.createElement('iframe');" ++
            "  document.body.appendChild(frame);" ++
            "  const placeholder = frame.contentDocument;" ++
            "  if (!placeholder) return false;" ++
            "  const url = URL.createObjectURL(new Blob([], { type: 'text/html' }));" ++
            "  try {" ++
            "    const loadedDocument = new Promise((resolve, reject) => {" ++
            "      frame.onload = () => {" ++
            "        const committed = frame.contentDocument;" ++
            "        if (committed) resolve(committed);" ++
            "        else reject(new Error('empty Blob navigation lost its document'));" ++
            "      };" ++
            "      frame.src = url;" ++
            "    });" ++
            "    const committed = await loadedDocument;" ++
            "    return committed === false ? false : (committed === placeholder) === false;" ++
            "  } finally {" ++
            "    URL.revokeObjectURL(url);" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "an empty HTML Blob navigation replaces the about:blank document",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "HTML DOMParser keeps a leading processing instruction as a comment")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const parsed = new DOMParser().parseFromString('<?xml version=\"1.0\">Hi', 'text/html');" ++
            "  const children = Array.from(parsed.childNodes);" ++
            "  const comment = children[0];" ++
            "  if (!comment) return false;" ++
            "  comment.nodeValue = 'changed comment';" ++
            "  const tree = {" ++
            "    children: children.map((node) => ({" ++
            "      nodeType: node.nodeType," ++
            "      nodeName: node.nodeName," ++
            "      nodeValue: node.nodeValue," ++
            "    }))," ++
            "    commentValue: comment.nodeValue," ++
            "  };" ++
            "  return JSON.stringify(tree) === JSON.stringify({" ++
            "    children: [" ++
            "      { nodeType: 8, nodeName: '#comment', nodeValue: 'changed comment' }," ++
            "      { nodeType: 1, nodeName: 'HTML', nodeValue: null }," ++
            "    ]," ++
            "    commentValue: 'changed comment'," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "HTML DOMParser keeps a leading processing instruction as a comment",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a loading=lazy iframe does not delay the window load event")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-lazy-no-load-block.html", 30_000);
        let ok = false;
        if (nav_ok) {
            const load_ok = client.evalTrue(
                "typeof window.__windowLoadAt === 'number' && window.__windowLoadAt < 1500",
            );
            const saw_ok = client.waitForTrue("window.__iframeSawWindowLoaded === true", 6_000);
            ok = load_ok && saw_ok;
        }
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "a loading=lazy iframe does not delay the window load event",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an iframe detached mid-fetch does not hold the load event to the cap")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-detach-before-load.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "typeof window.__loadAt === 'number' && window.__loadAt < 3000",
        );
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "an iframe detached mid-fetch does not hold the load event to the cap",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "setDocumentContent does not inherit an iframe gate from the outgoing document")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        let ok = false;
        if (nav_ok) {
            const tree_res = client.send("Page.getFrameTree", "{}") catch "";
            if (tree_res.len > 0) {
                defer alloc.free(tree_res);
                if (fid := extractJsonString(tree_res, "id")) {
                    const html_payload =
                        "<!doctype html><p id=replaced>no iframes here</p>" ++
                        "<script>window.__t0=Date.now();window.__loadAt=null;" ++
                        "addEventListener('load',function(){window.__loadAt=Date.now()-window.__t0;});</script>";
                    let set_buf: std.ArrayList(u8) = .empty;
                    defer set_buf.deinit(alloc);
                    const prep_ok = blk: {
                        set_buf.appendSlice(alloc, "{\"frameId\":\"") catch break :blk false;
                        set_buf.appendSlice(alloc, fid) catch break :blk false;
                        set_buf.appendSlice(alloc, "\",\"html\":\"<!doctype html><p id=replaced>no iframes here</p><script>window.__t0=Date.now();window.__loadAt=null;addEventListener('load',function(){window.__loadAt=Date.now()-window.__t0;});</script>\"}") catch break :blk false;
                        break :blk true;
                    };
                    * = html_payload;
                    if (prep_ok) {
                        const set_res = client.send("Page.setDocumentContent", set_buf.items) catch "";
                        if (set_res.len > 0) {
                            defer alloc.free(set_res);
                            const text_ok = client.evalTrue(
                                "document.getElementById('replaced')?.textContent === 'no iframes here'",
                            );
                            const load_ready = client.waitForTrue("typeof window.__loadAt === 'number'", 6_000);
                            const load_ok = load_ready && client.evalTrue(
                                "window.__loadAt !== null && window.__loadAt < 3000",
                            );
                            ok = text_ok && load_ok;
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "setDocumentContent does not inherit an iframe gate from the outgoing document",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an iframe without src fires its about:blank load before appendChild returns")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const events = [];" ++
            "  const frame = document.createElement('iframe');" ++
            "  frame.onload = () => { events.push(frame.contentDocument ? 'load' : 'load without document'); };" ++
            "  document.body.appendChild(frame);" ++
            "  events.push('appendChild returned');" ++
            "  return JSON.stringify(events) === '[\"load\",\"appendChild returned\"]';" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_load_order",
            *passed,
            *failed,
            "an iframe without src fires its about:blank load before appendChild returns",
            ok,
        );
    }

    std.debug.print("[e2e_iframe_load_order] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
