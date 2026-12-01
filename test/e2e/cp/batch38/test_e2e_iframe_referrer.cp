import { CdpClient, checkCase, shouldRunCase, appendJsonEscaped } from "./batch38_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/iframe-referrer-host.html";

const STATIC_FRAME_REFERRERS: []const u8 =
    "(() => {" ++
    "  const d = document.getElementById('echo').contentDocument;" ++
    "  return { sent: JSON.parse(d.getElementById('h').textContent).referer, referrer: d.referrer };" ++
    "})()";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_referrer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a static same-origin frame reports the Referer its request sent")) {
        const nav_ok = client.gotoLoad(HOST, 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const got = " ++ STATIC_FRAME_REFERRERS ++ ";" ++
            "  return got.sent === '" ++ HOST ++ "' && got.referrer === '" ++ HOST ++ "';" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "a static same-origin frame reports the Referer its request sent",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the frame's Referer and document.referrer agree under strict-origin")) {
        const nav_ok = client.gotoLoad(HOST ++ "?policy=strict-origin", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const got = " ++ STATIC_FRAME_REFERRERS ++ ";" ++
            "  return got.sent === 'https://ks.invalid/' && got.referrer === 'https://ks.invalid/';" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "the frame's Referer and document.referrer agree under strict-origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a nested frame fetches under its embedder frame's policy")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-referrer-nested-host.html", 30_000);
        let ok = false;
        if (nav_ok) {
            const tree_res = client.send("Page.getFrameTree", "{}") catch "";
            if (tree_res.len > 0) {
                defer alloc.free(tree_res);
                let expr_buf: std.ArrayList(u8) = .empty;
                defer expr_buf.deinit(alloc);
                const prep_ok = blk: {
                    expr_buf.appendSlice(alloc, "(() => { const r = JSON.parse(\"") catch break :blk false;
                    appendJsonEscaped(alloc, *expr_buf, tree_res) catch break :blk false;
                    expr_buf.appendSlice(alloc, "\"); const gc = r.result?.frameTree?.childFrames?.[0]?.childFrames?.[0]?.frame; return !!gc && new URL(gc.url).searchParams.get('referer') === 'https://ks.invalid/'; })()") catch break :blk false;
                    break :blk true;
                };
                if (prep_ok) {
                    ok = client.evalTrue(expr_buf.items);
                }
            }
        }
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "a nested frame fetches under its embedder frame's policy",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the initial about:blank document takes its creator's URL and is quirks")) {
        const nav_ok = client.gotoLoad(HOST, 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const d = document.getElementById('initial').contentDocument;" ++
            "  return d.referrer === '" ++ HOST ++ "' && d.compatMode === 'BackCompat' && d.doctype === null;" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "the initial about:blank document takes its creator's URL and is quirks",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "dynamic frames: same-origin gets the full URL, about:blank the origin")) {
        const nav_ok = client.gotoLoad(HOST, 30_000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const f = document.createElement('iframe');" ++
            "  const loaded = () => new Promise((r) => { f.onload = r; });" ++
            "  document.body.appendChild(f);" ++
            "  const initial = f.contentDocument.referrer;" ++
            "  let p = loaded();" ++
            "  f.src = '/__fixtures/iframe-child.html';" ++
            "  await p;" ++
            "  const child = f.contentDocument.referrer;" ++
            "  p = loaded();" ++
            "  f.src = 'about:blank';" ++
            "  await p;" ++
            "  return initial === '" ++ HOST ++ "' && child === '" ++ HOST ++ "' && f.contentDocument.referrer === 'https://ks.invalid/';" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "dynamic frames: same-origin gets the full URL, about:blank the origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a DOMParser document has an empty referrer and its doctype")) {
        const ok = client.evalTrue(
            "(() => {" ++
            "  const p = new DOMParser();" ++
            "  const std = p.parseFromString('<!DOCTYPE html><p>x', 'text/html');" ++
            "  const legacy = p.parseFromString(" ++
            "    '<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\"><p>x'," ++
            "    'text/html'" ++
            "  );" ++
            "  const none = p.parseFromString('<p>x', 'text/html');" ++
            "  return std.referrer === ''" ++
            "    && std.doctype.name === 'html' && std.doctype === std.doctype" ++
            "    && legacy.doctype.name === 'html'" ++
            "    && legacy.doctype.publicId === '-//W3C//DTD HTML 4.01//EN'" ++
            "    && legacy.doctype.systemId === 'http://www.w3.org/TR/html4/strict.dtd'" ++
            "    && none.doctype === null;" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "a DOMParser document has an empty referrer and its doctype",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Request keeps its referrer and fetch() sends it")) {
        const nav_ok = client.gotoLoad(HOST, 30_000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const req = new Request('/__fixtures/echo-headers.json', { referrer: '/some/path' });" ++
            "  const echoed = await fetch(req).then((r) => r.json());" ++
            "  let threw = '';" ++
            "  try { new Request('/x', { referrerPolicy: 'bogus' }); } catch (e) { threw = e.name; }" ++
            "  return req.referrer === 'https://ks.invalid/some/path'" ++
            "    && req.clone().referrer === 'https://ks.invalid/some/path'" ++
            "    && new Request('/x').referrer === 'about:client'" ++
            "    && new Request('/x').referrerPolicy === ''" ++
            "    && new Request('/x', { referrer: '' }).referrer === ''" ++
            "    && new Request('/x', { referrer: 'https://other.invalid/' }).referrer === 'about:client'" ++
            "    && echoed.referer === 'https://ks.invalid/some/path'" ++
            "    && threw === 'TypeError';" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_referrer",
            *passed,
            *failed,
            "Request keeps its referrer and fetch() sends it",
            ok,
        );
    }

    std.debug.print("[e2e_iframe_referrer] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
