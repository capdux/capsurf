import { CdpClient, checkCase, decodePng, shouldRunCase, sleepMs } from "./batch65_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tldraw_app_shell] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "scheduler.postTask runs the callback as a later task")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const seen = [];" ++
            "  const scheduler = Reflect.get(globalThis, 'scheduler');" ++
            "  const task = scheduler.postTask(() => { seen.push('task'); return 7; });" ++
            "  queueMicrotask(() => seen.push('microtask'));" ++
            "  seen.push('sync');" ++
            "  const value = await task;" ++
            "  const order = [...seen, String(value)];" ++
            "  return JSON.stringify(order) === JSON.stringify(['sync', 'microtask', 'task', '7']);" ++
            "})()",
        );
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "scheduler.postTask runs the callback as a later task",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "IndexedDB stores and reads back a record")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const db = await new Promise((resolve, reject) => {" ++
            "    const req = indexedDB.open('ks-test', 1);" ++
            "    req.onupgradeneeded = () => req.result.createObjectStore('records');" ++
            "    req.onsuccess = () => resolve(req.result);" ++
            "    req.onerror = () => reject(req.error);" ++
            "  });" ++
            "  await new Promise((resolve, reject) => {" ++
            "    const tx = db.transaction('records', 'readwrite');" ++
            "    tx.objectStore('records').put({ shape: 'draw' }, 'a');" ++
            "    tx.oncomplete = () => resolve();" ++
            "    tx.onerror = () => reject(tx.error);" ++
            "  });" ++
            "  const names = (await indexedDB.databases()).map((d) => d.name);" ++
            "  const record = await new Promise((resolve, reject) => {" ++
            "    const req = db.transaction('records').objectStore('records').get('a');" ++
            "    req.onsuccess = () => resolve(req.result);" ++
            "    req.onerror = () => reject(req.error);" ++
            "  });" ++
            "  return JSON.stringify({ names, record }) === JSON.stringify({ names: ['ks-test'], record: { shape: 'draw' } });" ++
            "})()",
        );
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "IndexedDB stores and reads back a record",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "ctx.fill(Path2D) paints the path and keeps the default path")) {
        const vp_ok = client.setViewport(200, 100);
        const set_ok = vp_ok && client.setContent(
            "<body style=\"margin:0;background:#fff\"><canvas id=\"c\" width=\"200\" height=\"100\"></canvas>" ++
            "<script>" ++
            "  const ctx = document.getElementById('c').getContext('2d');" ++
            "  ctx.fillStyle = '#e00';" ++
            "  ctx.beginPath();" ++
            "  ctx.rect(0, 0, 40, 40);" ++
            "  const outline = new Path2D('M100 0h40v40h-40z');" ++
            "  const moved = new Path2D();" ++
            "  moved.addPath(outline, { e: 20, f: 50 });" ++
            "  const dropped = new Path2D();" ++
            "  dropped.addPath(new Path2D('M60 60h20v20h-20z'), { e: NaN });" ++
            "  ctx.fill(outline);" ++
            "  ctx.fill(moved);" ++
            "  ctx.fill(dropped);" ++
            "  ctx.fill();" ++
            "</script>",
        );
        let ok = false;
        if (set_ok) {
            sleepMs(300);
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer png.deinit(alloc);
                    const px_ok = png.isRedAt(20, 20) &&
                        png.isRedAt(120, 20) &&
                        png.isRedAt(140, 70) &&
                        !png.isRedAt(70, 20) &&
                        !png.isRedAt(110, 70) &&
                        !png.isRedAt(70, 70);
                    const misuse_ok = client.evalTrue(
                        "(() => {" ++
                        "  try {" ++
                        "    Path2D.prototype.moveTo.call({}, 0, 0);" ++
                        "    return false;" ++
                        "  } catch (err) {" ++
                        "    return String(Reflect.get(Object(err), 'name')) === 'TypeError';" ++
                        "  }" ++
                        "})()",
                    );
                    ok = px_ok && misuse_ok;
                }
            }
        }
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "ctx.fill(Path2D) paints the path and keeps the default path",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a trusted pointermove lists itself as a coalesced event")) {
        const vp_ok = client.setViewport(200, 100);
        const set_ok = vp_ok && client.setContent(
            "<body style=\"margin:0\"><div style=\"width:200px;height:100px\"></div>" ++
            "<script>" ++
            "  window.moves = [];" ++
            "  addEventListener('pointermove', (e) => {" ++
            "    const list = e.getCoalescedEvents();" ++
            "    window.moves.push({ n: list.length, x: list[0]?.clientX, type: list[0]?.type });" ++
            "  });" ++
            "</script>",
        );
        const move_ok = set_ok && client.mouseMove(50, 50);
        const ok = move_ok && client.evalTrue(
            "(() => {" ++
            "  const m = Reflect.get(window, 'moves').at(-1);" ++
            "  return JSON.stringify(m) === JSON.stringify({ n: 1, x: 50, type: 'pointermove' });" ++
            "})()",
        );
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "a trusted pointermove lists itself as a coalesced event",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a pointer-events:all button takes the click back from its layer")) {
        const vp_ok = client.setViewport(400, 300);
        const set_ok = vp_ok && client.setContent(
            "<body style=\"margin:0\"><div style=\"position:relative;width:400px;height:300px\">" ++
            "  <span dir=\"ltr\"><div id=\"canvas\" style=\"position:absolute;inset:0;width:100%;height:100%\"></div></span>" ++
            "  <div id=\"layer\" style=\"position:relative;height:100%;z-index:300;pointer-events:none\">" ++
            "    <button id=\"tool\" style=\"position:absolute;left:20px;bottom:20px;width:40px;height:40px;pointer-events:all\"></button>" ++
            "  </div>" ++
            "</div>" ++
            "<script>" ++
            "  window.clicks = [];" ++
            "  addEventListener('click', (e) => window.clicks.push(e.target.id));" ++
            "</script>",
        );
        const top_ok = set_ok && client.evalTrue(
            "document.getElementById('layer')?.getBoundingClientRect().top === 0",
        );
        const click_ok = top_ok && client.clickAt(40, 260) && client.clickAt(200, 100);
        const ok = click_ok && client.evalTrue(
            "JSON.stringify(Reflect.get(window, 'clicks')) === JSON.stringify(['tool', 'canvas'])",
        );
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "a pointer-events:all button takes the click back from its layer",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a mouse move fires pointer boundary events before mouse ones")) {
        const vp_ok = client.setViewport(400, 300);
        const set_ok = vp_ok && client.setContent(
            "<body style=\"margin:0\">" ++
            "<div id=\"a\" style=\"position:absolute;left:0;top:0;width:100px;height:100px\"></div>" ++
            "<div id=\"b\" style=\"position:absolute;left:200px;top:0;width:100px;height:100px\"></div>" ++
            "<script>" ++
            "  window.log = [];" ++
            "  for (const t of ['pointerover', 'pointerenter', 'pointerout', 'pointerleave'," ++
            "                   'mouseover', 'mouseenter', 'mouseout', 'mouseleave']) {" ++
            "    document.addEventListener(t, (e) => {" ++
            "      if (e.target.id) log.push(t + ':' + e.target.id + (e.pointerType ? '/' + e.pointerType : ''));" ++
            "    }, true);" ++
            "  }" ++
            "</script>",
        );
        let move_ok = set_ok;
        if (move_ok) {
            move_ok = client.mouseMove(350, 250);
            sleepMs(100);
        }
        if (move_ok) {
            move_ok = client.mouseMove(50, 50);
            sleepMs(100);
        }
        if (move_ok) {
            move_ok = client.mouseMove(250, 50);
            sleepMs(100);
        }
        const ok = move_ok && client.evalTrue(
            "JSON.stringify(Reflect.get(window, 'log')) === JSON.stringify([" ++
            "  'pointerover:a/mouse', 'pointerenter:a/mouse', 'mouseover:a', 'mouseenter:a'," ++
            "  'pointerout:a/mouse', 'pointerleave:a/mouse', 'pointerover:b/mouse', 'pointerenter:b/mouse'," ++
            "  'mouseout:a', 'mouseleave:a', 'mouseover:b', 'mouseenter:b'" ++
            "])",
        );
        checkCase(
            "e2e_tldraw_app_shell",
            *passed,
            *failed,
            "a mouse move fires pointer boundary events before mouse ones",
            ok,
        );
    }

    std.debug.print("[e2e_tldraw_app_shell] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
