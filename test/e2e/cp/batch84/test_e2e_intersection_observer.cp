import { CdpClient, checkCase, shouldRunCase, nowMs } from "./batch84_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_intersection_observer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let first_case = true;

    if (shouldRunCase(case_filter, "intersection-observer-reports-geometry-thresholds-margins-and-lifecycle")) {
        first_case = false;
        const ok = client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#below{margin-top:150px;width:40px;height:20px}#visible{width:40px;height:20px}</style><div id=\"visible\"></div><div id=\"below\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const below = document.getElementById('below');" ++
                "  const visible = document.getElementById('visible');" ++
                "  const seen = [];" ++
                "  const observer = new IntersectionObserver(" ++
                "    function (entries) {" ++
                "      seen.push({" ++
                "        thisIsObserver: this === observer," ++
                "        secondIsObserver: arguments[1] === observer," ++
                "        entries: entries.map((entry) => ({" ++
                "          target: entry.target.id," ++
                "          is: entry.isIntersecting," ++
                "          ratio: entry.intersectionRatio," ++
                "          hasRects: !!entry.boundingClientRect && !!entry.intersectionRect," ++
                "          hasRoot: !!entry.rootBounds," ++
                "          time: typeof entry.time," ++
                "          isEntry: entry instanceof IntersectionObserverEntry," ++
                "          isVisible: entry.isVisible," ++
                "        }))," ++
                "      });" ++
                "      if (seen.length === 1) {" ++
                "        const e = seen[0];" ++
                "        const hasBelow = e.entries.some((x) => x.target === 'below' && x.is === false);" ++
                "        const hasVisible = e.entries.some((x) => x.target === 'visible' && x.is === true && x.hasRoot === true);" ++
                "        resolve(e.thisIsObserver === true && e.secondIsObserver === true && hasBelow && hasVisible);" ++
                "      }" ++
                "    }," ++
                "    { threshold: [0, 0.5, 1] }" ++
                "  );" ++
                "  observer.observe(below);" ++
                "  observer.observe(visible);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-reports-geometry-thresholds-margins-and-lifecycle", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-observers-are-independent-and-lifecycle-methods-drain-records")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<div id=\"target\"></div>")
            && client.evalTrue(
                "(() => {" ++
                "  const target = document.getElementById('target');" ++
                "  let first = 0;" ++
                "  let second = 0;" ++
                "  const one = new IntersectionObserver(() => { first++; });" ++
                "  const two = new IntersectionObserver(() => { second++; });" ++
                "  one.observe(target);" ++
                "  two.observe(target);" ++
                "  const drained = one.takeRecords().length;" ++
                "  one.disconnect();" ++
                "  two.unobserve(target);" ++
                "  const oneMethods = ['observe', 'unobserve', 'disconnect', 'takeRecords'].every((name) => name in one);" ++
                "  return drained === 0 && first === 0 && second === 0 && oneMethods === true;" ++
                "})()",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-observers-are-independent-and-lifecycle-methods-drain-records", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-uses-viewport-coordinates-after-document-scroll")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#before,#after{height:400px}#target{width:40px;height:20px}</style><div id=\"before\"></div><div id=\"target\"></div><div id=\"after\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  const entries = [];" ++
                "  let settled = false;" ++
                "  const finish = () => {" ++
                "    if (settled) return;" ++
                "    settled = true;" ++
                "    const mapped = entries.map((entry) => ({" ++
                "      isIntersecting: entry.isIntersecting," ++
                "      top: entry.boundingClientRect.top," ++
                "      rootTop: entry.rootBounds ? entry.rootBounds.top : undefined," ++
                "    }));" ++
                "    resolve(mapped.length === 2" ++
                "      && mapped[0].isIntersecting === false" ++
                "      && mapped[1].isIntersecting === true" ++
                "      && mapped[1].top < 100" ++
                "      && mapped[1].rootTop === 0);" ++
                "  };" ++
                "  const observer = new IntersectionObserver((changes) => {" ++
                "    entries.push(...changes);" ++
                "    if (entries.length === 1) {" ++
                "      setTimeout(() => window.scrollTo(0, 400), 0);" ++
                "    } else {" ++
                "      finish();" ++
                "    }" ++
                "  });" ++
                "  observer.observe(target);" ++
                "  setTimeout(finish, 500);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-uses-viewport-coordinates-after-document-scroll", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-zeroes-every-rect-for-a-boxless-target")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#target{display:none}</style><div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    resolve(entry.boundingClientRect.width === 0" ++
                "      && entry.boundingClientRect.height === 0" ++
                "      && entry.intersectionRect.width === 0" ++
                "      && entry.intersectionRect.height === 0" ++
                "      && entry.rootBounds && entry.rootBounds.width === 0" ++
                "      && entry.rootBounds.height === 0" ++
                "      && entry.isIntersecting === false);" ++
                "  }).observe(target);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-zeroes-every-rect-for-a-boxless-target", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-reports-a-target-outside-an-explicit-root-as-non-intersecting")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#root,#target{width:40px;height:20px}</style><div id=\"root\"></div><div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const root = document.getElementById('root');" ++
                "  const target = document.getElementById('target');" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    resolve(entry.isIntersecting === false && entry.intersectionRatio === 0);" ++
                "  }, { root }).observe(target);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-reports-a-target-outside-an-explicit-root-as-non-intersecting", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-measures-svg-descendants-from-the-svg-snapshot")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}</style><svg width=\"100\" height=\"100\" viewBox=\"0 0 100 100\"><rect id=\"target\" x=\"10\" y=\"20\" width=\"30\" height=\"40\"/></svg>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    const r = entry.boundingClientRect;" ++
                "    resolve(r.x === 10 && r.y === 20 && r.width === 30 && r.height === 40 && entry.intersectionRatio === 1 && entry.isIntersecting === true);" ++
                "  }).observe(target);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-measures-svg-descendants-from-the-svg-snapshot", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-reports-callback-errors-and-continues-delivery")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  const errors = [];" ++
                "  let secondCallback = false;" ++
                "  let settled = false;" ++
                "  const finish = () => {" ++
                "    if (settled) return;" ++
                "    settled = true;" ++
                "    resolve(errors.some((m) => m.includes('intersection callback failed')) && secondCallback === true);" ++
                "  };" ++
                "  window.onerror = (_message, _source, _line, _column, error) => {" ++
                "    errors.push((error && error.message) || String(error));" ++
                "    if (secondCallback) finish();" ++
                "  };" ++
                "  new IntersectionObserver(() => { throw new Error('intersection callback failed'); }).observe(target);" ++
                "  new IntersectionObserver(() => {" ++
                "    secondCallback = true;" ++
                "    if (errors.length > 0) finish();" ++
                "  }).observe(target);" ++
                "  setTimeout(finish, 500);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-reports-callback-errors-and-continues-delivery", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-exposes-the-webidl-shaped-api-surface")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<div id=\"root\"></div>")
            && client.evalTrue(
                "(() => {" ++
                "  const root = document.getElementById('root');" ++
                "  const observer = new IntersectionObserver(() => {}, { root: document, rootMargin: '', threshold: [] });" ++
                "  const EntryCtor = IntersectionObserverEntry;" ++
                "  const entry = new EntryCtor({" ++
                "    time: 0," ++
                "    rootBounds: null," ++
                "    boundingClientRect: {}," ++
                "    intersectionRect: {}," ++
                "    isIntersecting: false," ++
                "    isVisible: false," ++
                "    intersectionRatio: 0," ++
                "    target: root," ++
                "  });" ++
                "  const rootDescriptor = Object.getOwnPropertyDescriptor(IntersectionObserver.prototype, 'root');" ++
                "  const th = [...observer.thresholds];" ++
                "  return observer.root === document" ++
                "    && observer.rootMargin === '0px 0px 0px 0px'" ++
                "    && th.length === 1 && th[0] === 0" ++
                "    && Boolean(rootDescriptor) === true" ++
                "    && Object.prototype.hasOwnProperty.call(observer, 'root') === false" ++
                "    && entry.target === root" ++
                "    && entry.isIntersecting === false;" ++
                "})()",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-exposes-the-webidl-shaped-api-surface", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-returns-the-margin-expanded-root-bounds")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    const rb = entry.rootBounds;" ++
                "    resolve(rb.left === -40 && rb.top === -10 && rb.right === 220 && rb.bottom === 130);" ++
                "  }, { rootMargin: '10px 20px 30px 40px' }).observe(target);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-returns-the-margin-expanded-root-bounds", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-converts-absolute-margin-units-before-expanding-root-bounds")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const observer = new IntersectionObserver(([entry]) => {" ++
                "    const rb = entry.rootBounds;" ++
                "    resolve(observer.rootMargin === '96px 75px 10% 32px'" ++
                "      && observer.scrollMargin === '37px 9px 37px 9px'" ++
                "      && rb.left === -32 && rb.top === -96 && rb.right === 275 && rb.bottom === 110);" ++
                "  }, { rootMargin: '1in 2cm 10% 2pc', scrollMargin: '10mm 10q' });" ++
                "  observer.observe(document.getElementById('target'));" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-converts-absolute-margin-units-before-expanding-root-bounds", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-clips-through-scroll-containers-and-expands-them-by-scrollmargin")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#scroller{overflow:hidden;width:100px;height:50px}#spacer{height:60px}#target{width:40px;height:20px}</style><div id=\"scroller\"><div id=\"spacer\"></div><div id=\"target\"></div></div>")
            && client.evalTrue(
                "(() => {" ++
                "  const target = document.getElementById('target');" ++
                "  const observe = (init) => new Promise((resolve) => {" ++
                "    new IntersectionObserver(([entry]) => resolve({" ++
                "      isIntersecting: entry.isIntersecting," ++
                "      ratio: entry.intersectionRatio," ++
                "      top: entry.intersectionRect.top," ++
                "      bottom: entry.intersectionRect.bottom," ++
                "    }), init).observe(target);" ++
                "  });" ++
                "  return Promise.all([observe({}), observe({ scrollMargin: '20px' })]).then(([a, b]) =>" ++
                "    a.isIntersecting === false && a.ratio === 0 && a.top === 0 && a.bottom === 0" ++
                "    && b.isIntersecting === true && b.ratio === 0.5 && b.top === 60 && b.bottom === 70" ++
                "  );" ++
                "})()",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-clips-through-scroll-containers-and-expands-them-by-scrollmargin", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-keeps-the-static-x-of-a-fixed-target-with-auto-insets")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>body{margin:8px}#target{position:fixed;top:-1000px;width:0;height:0}</style><div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    resolve(entry.boundingClientRect.left === 8 && entry.boundingClientRect.top === -1000);" ++
                "  }).observe(document.getElementById('target'));" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-keeps-the-static-x-of-a-fixed-target-with-auto-insets", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-sees-an-inline-block-target-on-its-nowrap-line")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>body{margin:8px}.s{display:inline-block;width:300px}#t{display:inline-block;width:50px;height:50px}</style><div id=\"line\" style=\"white-space:nowrap\"><div class=\"s\"></div> <div id=\"t\"></div> <div class=\"s\"></div></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  new IntersectionObserver(([entry]) => {" ++
                "    resolve(entry.boundingClientRect.top === 8" ++
                "      && entry.boundingClientRect.left > 300" ++
                "      && document.getElementById('line').getBoundingClientRect().height > 50" ++
                "      && entry.isIntersecting === false);" ++
                "  }).observe(document.getElementById('t'));" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-sees-an-inline-block-target-on-its-nowrap-line", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-clips-by-ancestor-clip-path-insets-grown-by-scrollmargin")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#clip{clip-path:inset(0 0 10px 0)}#scroller{overflow:hidden;clip-path:inset(0 0 30px 0);height:50px}#spacer{height:25px}#t1,#t2{width:40px;height:20px}</style><div id=\"clip\"><div id=\"t1\"></div></div><div id=\"scroller\"><div id=\"spacer\"></div><div id=\"t2\"></div></div>")
            && client.evalTrue(
                "(() => {" ++
                "  const observe = (id, init) => new Promise((resolve) => {" ++
                "    new IntersectionObserver(([entry]) => resolve([entry.isIntersecting, entry.intersectionRatio]), init).observe(document.getElementById(id));" ++
                "  });" ++
                "  return Promise.all([observe('t1', {}), observe('t2', {}), observe('t2', { scrollMargin: '10px' })]).then(([a, b, c]) =>" ++
                "    a[0] === true && a[1] === 0.5 && b[0] === false && b[1] === 0 && c[0] === true && c[1] === 0.25" ++
                "  );" ++
                "})()",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-clips-by-ancestor-clip-path-insets-grown-by-scrollmargin", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-bounds-paint-prep-during-per-frame-mutations")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        let ok = false;
        if (ready && client.setViewport(200, 100)) {
            let html: std.ArrayList(u8) = .empty;
            defer html.deinit(alloc);
            let build_ok = true;
            html.appendSlice(alloc, "<style>html,body{margin:0}.target{width:20px;height:20px}</style><div id=\"text\">start</div>") catch { build_ok = false; };
            let i: usize = 0;
            while (build_ok && i < 1000) : (i += 1) {
                html.appendSlice(alloc, "<div>filler</div>") catch { build_ok = false; };
            }
            i = 0;
            while (build_ok && i < 20) : (i += 1) {
                html.appendSlice(alloc, "<div class=target></div>") catch { build_ok = false; };
            }

            if (build_ok && client.setContent(html.items)) {
                const init_ok = client.evalTrue(
                    "new Promise((resolve) => {" ++
                    "  const targets = document.querySelectorAll('.target');" ++
                    "  const observer = new IntersectionObserver((entries) => {" ++
                    "    if (entries.length === targets.length) resolve(true);" ++
                    "  });" ++
                    "  targets.forEach((target) => observer.observe(target));" ++
                    "  window.__costObserver = observer;" ++
                    "})",
                );
                if (init_ok) {
                    if (before := client.getPaintPrepares()) {
                        const started = nowMs();
                        const raf_ok = client.evalTrue(
                            "new Promise((resolve) => {" ++
                            "  const text = document.getElementById('text').firstChild;" ++
                            "  let frames = 0;" ++
                            "  const tick = () => {" ++
                            "    text.textContent = String(++frames);" ++
                            "    if (frames === 60) {" ++
                            "      window.__costObserver.disconnect();" ++
                            "      resolve(true);" ++
                            "    } else {" ++
                            "      requestAnimationFrame(tick);" ++
                            "    }" ++
                            "  };" ++
                            "  requestAnimationFrame(tick);" ++
                            "})",
                        );
                        const elapsed = nowMs() - started;
                        if (raf_ok) {
                            if (after := client.getPaintPrepares()) {
                                const limit = @divTrunc(elapsed + 249, 250) + 8;
                                ok = (after - before) <= limit;
                            }
                        }
                    }
                }
            }
        }
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-bounds-paint-prep-during-per-frame-mutations", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-reports-a-quiet-layout-mutation-promptly")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#target{margin-top:150px;width:40px;height:20px}</style><div id=\"target\"></div>")
            && client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const target = document.getElementById('target');" ++
                "  let initial = false;" ++
                "  let entered = false;" ++
                "  let settled = false;" ++
                "  const finish = () => {" ++
                "    if (settled) return;" ++
                "    settled = true;" ++
                "    observer.disconnect();" ++
                "    resolve(initial === true && entered === true);" ++
                "  };" ++
                "  const observer = new IntersectionObserver((entries) => {" ++
                "    const entry = entries[0];" ++
                "    if (!initial) {" ++
                "      initial = !entry.isIntersecting;" ++
                "      target.style.marginTop = '0px';" ++
                "      requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(finish, 0)));" ++
                "      setTimeout(finish, 300);" ++
                "    } else if (entry.isIntersecting) {" ++
                "      entered = true;" ++
                "    }" ++
                "  });" ++
                "  observer.observe(target);" ++
                "})",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-reports-a-quiet-layout-mutation-promptly", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-samples-element-scroll-without-paint-prep")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        let ok = false;
        if (ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}#scroller{overflow:auto;width:100px;height:50px}#spacer{height:80px}#target{width:40px;height:20px}</style><div id=\"scroller\"><div id=\"spacer\"></div><div id=\"target\"></div></div>")
        ) {
            const init_ok = client.evalTrue(
                "new Promise((resolve) => {" ++
                "  let entered;" ++
                "  window.__scrollEntered = new Promise((done) => { entered = done; });" ++
                "  const observer = new IntersectionObserver((entries) => {" ++
                "    if (entries[0].isIntersecting) {" ++
                "      observer.disconnect();" ++
                "      entered(true);" ++
                "    } else {" ++
                "      resolve(true);" ++
                "    }" ++
                "  });" ++
                "  observer.observe(document.getElementById('target'));" ++
                "})",
            );
            if (init_ok) {
                if (before := client.getPaintPrepares()) {
                    const entered_ok = client.evalTrue(
                        "(() => {" ++
                        "  document.getElementById('scroller').scrollTop = 60;" ++
                        "  return Promise.race([" ++
                        "    window.__scrollEntered," ++
                        "    new Promise((resolve) => setTimeout(() => resolve(false), 300))," ++
                        "  ]);" ++
                        "})()",
                    );
                    if (entered_ok) {
                        if (after := client.getPaintPrepares()) {
                            ok = (after - before) == 0;
                        }
                    }
                }
            }
        }
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-samples-element-scroll-without-paint-prep", ok);
    }

    if (shouldRunCase(case_filter, "intersection-observer-stays-silent-for-a-target-in-a-detached-document-until-adopted")) {
        const ready = if (first_case) true else client.resetPage();
        first_case = false;
        const ok = ready
            && client.setViewport(200, 100)
            && client.setContent("<style>html,body{margin:0}</style>")
            && client.evalTrue(
                "(async () => {" ++
                "  const target = document.implementation.createHTMLDocument('').createElement('div');" ++
                "  target.style.cssText = 'width:40px;height:20px';" ++
                "  const entries = [];" ++
                "  new IntersectionObserver((records) => {" ++
                "    for (const record of records) entries.push(record.isIntersecting);" ++
                "  }).observe(target);" ++
                "  await new Promise((resolve) => setTimeout(resolve, 200));" ++
                "  const beforeAdopt = entries.length;" ++
                "  document.body.appendChild(document.adoptNode(target));" ++
                "  await new Promise((resolve) => setTimeout(resolve, 200));" ++
                "  return beforeAdopt === 0 && entries.length === 1 && entries[0] === true;" ++
                "})()",
            );
        checkCase("e2e_intersection_observer", *passed, *failed, "intersection-observer-stays-silent-for-a-target-in-a-detached-document-until-adopted", ok);
    }

    std.debug.print("[e2e_intersection_observer] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
