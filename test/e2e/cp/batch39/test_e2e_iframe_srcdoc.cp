import {
    CdpClient,
    checkCase,
    decodePng,
    extractJsonString,
    nowMs,
    shouldRunCase,
    sleepMs,
} from "./batch39_helpers";

const IFRAME_HOST: []const u8 = "https://ks.invalid/__fixtures/iframe-host.html";
const SANDBOX_FACADE_HOST: []const u8 = "https://ks.invalid/__fixtures/sandbox-facade-host.html";

struct SandboxRow {
    name: []const u8,
    url: []const u8,
    ran: bool,
    origin: []const u8,
    cookie: []const u8,
    storage: []const u8,
}

fn enablePageAndRuntime(client: *CdpClient): bool {
    const p = client.send("Page.enable", "{}") catch return false;
    client.alloc.free(p);
    const r = client.send("Runtime.enable", "{}") catch return false;
    client.alloc.free(r);
    return true;
}

fn firstChildFrameId(client: *CdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.getFrameTree", "{}") catch return null;
    defer alloc.free(res);
    const cf_pos = std.mem.indexOf(u8, res, "\"childFrames\":[") orelse return null;
    const sub = res[cf_pos + "\"childFrames\":[".len..];
    if (sub.len == 0 || sub[0] == ']') return null;
    const fid = extractJsonString(sub, "id") orelse return null;
    if (fid.len == 0) return null;
    return alloc.dupe(u8, fid) catch null;
}

fn waitFirstChildFrameId(client: *CdpClient, alloc: std.mem.Allocator, timeout_ms: i64): ([]u8)? {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (fid := firstChildFrameId(client, alloc)) {
            return fid;
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) alloc.free(probe);
        sleepMs(20);
    }
    return firstChildFrameId(client, alloc);
}

fn waitChildContextByFrame(client: *CdpClient, frame_id: []const u8, timeout_ms: i64): i64? {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (cid := client.findContextIdByFrame(frame_id)) {
            return cid;
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) client.alloc.free(probe);
        sleepMs(20);
    }
    return client.findContextIdByFrame(frame_id);
}

fn waitAnyChildContext(client: *CdpClient, alloc: std.mem.Allocator, timeout_ms: i64): i64? {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (fid := firstChildFrameId(client, alloc)) {
            defer alloc.free(fid);
            if (cid := client.findContextIdByFrame(fid)) {
                return cid;
            }
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) alloc.free(probe);
        sleepMs(20);
    }
    return null;
}

fn waitChildMarkup(client: *CdpClient, ctx_id: i64, timeout_ms: i64): bool {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        const res = client.evaluateInContext(ctx_id, "document.getElementById('markup')?.textContent") catch "";
        if (res.len > 0) {
            defer client.alloc.free(res);
            if (std.mem.indexOf(u8, res, "\"value\":\"sandbox child markup\"") != null) {
                return true;
            }
        }
        sleepMs(50);
    }
    return false;
}

fn runOpaqueWorkerCase(client: *CdpClient, mode: []const u8, check_expr: []const u8): bool {
    if (!client.gotoLoad(IFRAME_HOST, 30_000)) return false;
    let js_buf: [512]u8 = undefined;
    const js = std.fmt.bufPrint(
        &js_buf,
        "(() => {{ window.__msgs = []; addEventListener('message', (e) => {{ window.__msgs.push(e.data); }}); const f = document.createElement('iframe'); f.setAttribute('sandbox', 'allow-scripts'); f.src = '/__fixtures/sandbox-worker-child.html?mode={s}'; document.body.appendChild(f); return true; }})()",
        .{mode},
    ) catch return false;
    if (!client.evalTrue(js)) return false;
    if (!client.waitForTrue("(window.__msgs || []).length === 1", 30_000)) return false;
    return client.evalTrue(check_expr);
}

fn recoverClientIfDead(client: *CdpClient, alloc: std.mem.Allocator, port: u16, dir: []const u8) {
    if (client.evalTrue("true")) return;
    client.close();
    client.deinit();
    client.* = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_srcdoc] relaunch error: {any}\n", .{e});
        return;
    };
}

fn recordCase(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    port: u16,
    dir: []const u8,
    passed: *u32,
    failed: *u32,
    name: []const u8,
    ok: bool,
) {
    checkCase("e2e_iframe_srcdoc", passed, failed, name, ok);
    if (!ok) {
        recoverClientIfDead(client, alloc, port, dir);
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_srcdoc] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1
    {
        const cname = "an iframe that gets srcdoc after insertion loads that content";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(IFRAME_HOST, 30_000) && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const frame = document.createElement('iframe');" ++
                "  document.body.appendChild(frame);" ++
                "  frame.srcdoc = '<p id=\"doc\">from srcdoc</p>';" ++
                "  frame.onload = () => resolve((frame.contentDocument?.getElementById('doc')?.textContent ?? null) === 'from srcdoc');" ++
                "  setTimeout(() => resolve(false), 15000);" ++
                "})",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 2
    {
        const cname = "an iframe with srcdoc set before insertion loads that content";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(IFRAME_HOST, 30_000) && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const frame = document.createElement('iframe');" ++
                "  frame.srcdoc = '<p id=\"doc\">before insertion</p>';" ++
                "  frame.onload = () => resolve((frame.contentDocument?.getElementById('doc')?.textContent ?? null) === 'before insertion');" ++
                "  document.body.appendChild(frame);" ++
                "  setTimeout(() => resolve(false), 15000);" ++
                "})",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 3
    {
        const cname = "srcdoc takes precedence over src";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(IFRAME_HOST, 30_000) && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const frame = document.createElement('iframe');" ++
                "  frame.src = '/__fixtures/iframe-child.html';" ++
                "  frame.srcdoc = '<p id=\"doc\">srcdoc wins</p>';" ++
                "  frame.onload = () => resolve((frame.contentDocument?.getElementById('doc')?.textContent ?? null) === 'srcdoc wins');" ++
                "  document.body.appendChild(frame);" ++
                "  setTimeout(() => resolve(false), 15000);" ++
                "})",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Cases 4-7: SANDBOX_ROWS
    const sandbox_rows: [4]SandboxRow = [
        SandboxRow{
            name: "no sandbox runs scripts with the real origin",
            url: "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html",
            ran: true,
            origin: "https://ks.invalid",
            cookie: "ok",
            storage: "ok",
        },
        SandboxRow{
            name: "sandbox=\"\" blocks scripts but still renders",
            url: "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html&sandbox=",
            ran: false,
            origin: "",
            cookie: "",
            storage: "",
        },
        SandboxRow{
            name: "allow-scripts keeps the origin opaque",
            url: "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html&sandbox=allow-scripts",
            ran: true,
            origin: "null",
            cookie: "SecurityError",
            storage: "SecurityError",
        },
        SandboxRow{
            name: "allow-scripts allow-same-origin keeps the real origin",
            url: "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html&sandbox=ALLOW-SCRIPTS%20allow-same-origin",
            ran: true,
            origin: "https://ks.invalid",
            cookie: "ok",
            storage: "ok",
        },
    ];

    for (row of sandbox_rows) {
        if (shouldRunCase(case_filter, row.name)) {
            let ok = false;
            if (enablePageAndRuntime(*client) && client.gotoLoad(row.url, 30_000)) {
                if (fid := waitFirstChildFrameId(*client, alloc, 20_000)) {
                    defer alloc.free(fid);
                    if (cid := waitChildContextByFrame(*client, fid, 20_000)) {
                        if (waitChildMarkup(*client, cid, 20_000)) {
                            if (!row.ran) {
                                ok = client.evalTrue("(window.__msgs || []).length === 0");
                            } else {
                                if (client.waitForTrue("(window.__msgs || []).length === 1", 20_000)) {
                                    let chk_buf: [512]u8 = undefined;
                                    const chk = std.fmt.bufPrint(
                                        &chk_buf,
                                        "(() => {{ const m = (window.__msgs || [])[0]; return !!m && m.origin === '{s}' && m.data?.ran === true && m.data?.cookie === '{s}' && m.data?.storage === '{s}'; }})()",
                                        .{ row.origin, row.cookie, row.storage },
                                    ) catch "";
                                    if (chk.len > 0 && client.evalTrue(chk)) {
                                        if (std.mem.eql(u8, row.origin, "null")) {
                                            const r2 = client.send("Runtime.enable", "{}") catch "";
                                            if (r2.len > 0) alloc.free(r2);
                                            const t0 = nowMs();
                                            while (client.countContextsByFrame(fid) < 2 && (nowMs() - t0) < 20_000) {
                                                const pr = client.evaluate("1") catch "";
                                                if (pr.len > 0) alloc.free(pr);
                                                sleepMs(20);
                                            }
                                            if (client.countContextsByFrame(fid) >= 2) {
                                                if (last_orig := client.lastContextOriginByFrame(fid)) {
                                                    ok = std.mem.eql(u8, last_orig, "://");
                                                }
                                            }
                                        } else {
                                            ok = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, row.name, ok);
        }
    }

    // Case 8
    {
        const cname = "localStorage and sessionStorage are distinct stores";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(IFRAME_HOST, 30_000) && client.evalTrue(
                "(() => {" ++
                "  localStorage.clear();" ++
                "  sessionStorage.clear();" ++
                "  localStorage.setItem('k', 'local');" ++
                "  return localStorage !== sessionStorage && sessionStorage.getItem('k') === null;" ++
                "})()",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 9
    {
        const cname = "an opaque child's own identity is null";
        if (shouldRunCase(case_filter, cname)) {
            let ok = false;
            const url = "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html&sandbox=allow-scripts";
            if (enablePageAndRuntime(*client) && client.gotoLoad(url, 30_000)) {
                if (cid := waitAnyChildContext(*client, alloc, 20_000)) {
                    const res = client.evaluateInContext(
                        cid,
                        "(async () => {" ++
                        "  const selfOrigin = await new Promise((resolve) => {" ++
                        "    addEventListener('message', (e) => resolve(e.origin), { once: true });" ++
                        "    window.postMessage('self', '*');" ++
                        "  });" ++
                        "  const specific = await new Promise((resolve) => {" ++
                        "    addEventListener('message', () => resolve('delivered'), { once: true });" ++
                        "    window.postMessage('self', 'https://ks.invalid');" ++
                        "    setTimeout(() => resolve('dropped'), 500);" ++
                        "  });" ++
                        "  return location.origin === 'null' && window.origin === 'null' && selfOrigin === 'null' && specific === 'dropped';" ++
                        "})()",
                    ) catch "";
                    if (res.len > 0) {
                        defer alloc.free(res);
                        ok = std.mem.indexOf(u8, res, "\"value\":true") != null;
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 10
    {
        const cname = "a sandbox attribute change applies to the next child navigation";
        if (shouldRunCase(case_filter, cname)) {
            let ok = false;
            if (enablePageAndRuntime(*client) && client.gotoLoad(IFRAME_HOST, 30_000)) {
                const s1 = client.evalTrue(
                    "(() => {" ++
                    "  window.__msgs = [];" ++
                    "  addEventListener('message', (e) => { window.__msgs.push(e.origin); });" ++
                    "  const f = document.createElement('iframe');" ++
                    "  f.setAttribute('sandbox', 'allow-scripts');" ++
                    "  f.src = 'https://ks-other.invalid/__fixtures/sandbox-child.html?a=1';" ++
                    "  document.body.appendChild(f);" ++
                    "  window.__frame = f;" ++
                    "  return true;" ++
                    "})()",
                );
                if (s1 && client.waitForTrue("JSON.stringify(window.__msgs) === JSON.stringify(['null'])", 20_000)) {
                    const s2 = client.evalTrue(
                        "(() => {" ++
                        "  const frame = window.__frame;" ++
                        "  frame.setAttribute('sandbox', 'allow-scripts allow-same-origin');" ++
                        "  frame.src = 'https://ks-other.invalid/__fixtures/sandbox-child.html?a=2';" ++
                        "  return true;" ++
                        "})()",
                    );
                    if (s2 && client.waitForTrue("JSON.stringify(window.__msgs) === JSON.stringify(['null', 'https://ks-other.invalid'])", 20_000)) {
                        ok = true;
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 11
    {
        const cname = "an old opaque document's unload message keeps its opaque origin";
        if (shouldRunCase(case_filter, cname)) {
            let ok = false;
            if (enablePageAndRuntime(*client) && client.gotoLoad(IFRAME_HOST, 30_000)) {
                const s1 = client.evalTrue(
                    "(() => {" ++
                    "  window.__msgs = [];" ++
                    "  addEventListener('message', (e) => { window.__msgs.push({ data: e.data, origin: e.origin }); });" ++
                    "  const f = document.createElement('iframe');" ++
                    "  f.id = 'probe';" ++
                    "  f.setAttribute('sandbox', 'allow-scripts');" ++
                    "  f.src = '/__fixtures/sandbox-unload-child.html?a=1';" ++
                    "  document.body.appendChild(f);" ++
                    "  return true;" ++
                    "})()",
                );
                if (s1) {
                    if (cid := waitAnyChildContext(*client, alloc, 20_000)) {
                        * = cid;
                        if (client.waitForTrue("(window.__msgs || []).length === 0", 20_000)) {
                            const s2 = client.evalTrue(
                                "(() => {" ++
                                "  const f = document.getElementById('probe');" ++
                                "  f.setAttribute('sandbox', 'allow-scripts allow-same-origin');" ++
                                "  f.src = '/__fixtures/sandbox-unload-child.html?a=2';" ++
                                "  return true;" ++
                                "})()",
                            );
                            if (s2 && client.waitForTrue("(window.__msgs || []).filter(m => m.data?.unload === 1 && String(m.data?.href ?? '').includes('a=1')).length === 1", 20_000)) {
                                ok = client.evalTrue("(window.__msgs || []).filter(m => m.data?.unload === 1 && String(m.data?.href ?? '').includes('a=1'))[0]?.origin === 'null'");
                            }
                        }
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 12
    {
        const cname = "a same-origin script-disabled child keeps its document";
        if (shouldRunCase(case_filter, cname)) {
            const url = "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fiframe-child.html&sandbox=allow-same-origin";
            const ok = client.gotoLoad(url, 30_000) && client.evalTrue(
                "(() => {" ++
                "  const f = document.getElementById('f');" ++
                "  return f.contentDocument !== null && (f.contentDocument?.getElementById('hdr')?.textContent ?? null) === 'Child heading';" ++
                "})()",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 13
    {
        const cname = "a script-disabled opaque child paints without a document";
        if (shouldRunCase(case_filter, cname)) {
            let ok = false;
            const url = "https://ks.invalid/__fixtures/sandbox-host.html?src=%2F__fixtures%2Fsandbox-child.html&sandbox=";
            if (client.gotoLoad(url, 30_000)) {
                if (shot := client.captureScreenshotClipPng(alloc, 100, 100, 1, 1)) {
                    defer alloc.free(shot);
                    if (png := decodePng(alloc, shot)) {
                        defer alloc.free(png.rgba);
                        const pixel_ok = png.rgba.len >= 4 && png.rgba[0] == 0 && png.rgba[1] == 0 && png.rgba[2] == 255;
                        const dom_ok = client.evalTrue(
                            "(() => {" ++
                            "  const f = document.getElementById('f');" ++
                            "  return f.contentDocument === null && (f.contentDocument?.getElementById('markup')?.textContent ?? null) === null && (window.__msgs || []).length === 0;" ++
                            "})()",
                        );
                        ok = pixel_ok && dom_ok;
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 14
    {
        const cname = "a static srcdoc keeps its document and its embedder base URL";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(SANDBOX_FACADE_HOST, 30_000) && client.evalTrue(
                "(() => {" ++
                "  const read = (id) => {" ++
                "    const f = document.getElementById(id);" ++
                "    const d = f.contentDocument;" ++
                "    return d !== null && d.baseURI === 'https://ks.invalid/__fixtures/sandbox-facade-host.html' && d.getElementById('a')?.getAttribute('href') === 'sibling.html';" ++
                "  };" ++
                "  return read('plain') && read('same');" ++
                "})()",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 15
    {
        const cname = "a script-disabled srcdoc facade carries no inline handlers";
        if (shouldRunCase(case_filter, cname)) {
            const ok = client.gotoLoad(SANDBOX_FACADE_HOST, 30_000) && client.evalTrue(
                "(() => {" ++
                "  const f = document.getElementById('handler');" ++
                "  const button = f.contentDocument?.getElementById('b') ?? null;" ++
                "  button?.dispatchEvent(new MouseEvent('click', { bubbles: true }));" ++
                "  return f.contentDocument !== null && (button?.getAttribute('onclick') ?? null) === null && (window.__ran ?? null) === null;" ++
                "})()",
            );
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 16
    {
        const cname = "an opaque child cannot construct a same-origin worker";
        if (shouldRunCase(case_filter, cname)) {
            const ok = runOpaqueWorkerCase(*client, "same-origin", "(window.__msgs || [])[0]?.sameOriginWorker === 'SecurityError'");
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 17
    {
        const cname = "an opaque child mints opaque blob URLs";
        if (shouldRunCase(case_filter, cname)) {
            const ok = runOpaqueWorkerCase(*client, "blob", "(() => { const m = (window.__msgs || [])[0]; return m?.blobOrigin === 'null' && /^blob:null\\//.test(String(m?.blobUrl ?? '')); })()");
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    // Case 18
    {
        const cname = "an opaque sandboxed srcdoc paints while contentDocument stays null";
        if (shouldRunCase(case_filter, cname)) {
            let ok = false;
            if (client.setContent("<!doctype html><style>html,body{margin:0}</style>")) {
                const loaded = client.evalTrue(
                    "new Promise((resolve) => {" ++
                    "  const frame = document.createElement('iframe');" ++
                    "  frame.setAttribute('sandbox', '');" ++
                    "  frame.srcdoc = \"<p style='margin:0;width:120px;height:120px;background:rgb(0,0,255)'>x</p>\";" ++
                    "  frame.onload = () => resolve(true);" ++
                    "  document.body.appendChild(frame);" ++
                    "  window.__frame = frame;" ++
                    "  setTimeout(() => resolve(false), 15000);" ++
                    "})",
                );
                if (loaded) {
                    if (shot := client.captureScreenshotClipPng(alloc, 60, 60, 1, 1)) {
                        defer alloc.free(shot);
                        if (png := decodePng(alloc, shot)) {
                            defer alloc.free(png.rgba);
                            const pixel_ok = png.rgba.len >= 4 && png.rgba[0] == 0 && png.rgba[1] == 0 && png.rgba[2] == 255;
                            const dom_ok = client.evalTrue("window.__frame.contentDocument === null");
                            ok = pixel_ok && dom_ok;
                        }
                    }
                }
            }
            recordCase(*client, alloc, port, dir, *passed, *failed, cname, ok);
        }
    }

    std.debug.print("[e2e_iframe_srcdoc] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
