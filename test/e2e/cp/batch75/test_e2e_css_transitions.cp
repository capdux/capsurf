import {
    CdpClient,
    checkCase,
    shouldRunCase,
    readLocalFileAlloc,
} from "./batch75_helpers";

fn runSampledTimeCase(client: *CdpClient, kind: []const u8): bool {
    const html =
        "<!doctype html><style>\n" ++
        "  #target { clip-path: inset(0px) }\n" ++
        "  @keyframes clip { from { clip-path: inset(0px) } to { clip-path: inset(1000px) } }\n" ++
        "</style><div id=\"target\"></div><div id=\"other\"></div>";
    if (!client.setContent(html)) return false;

    const expr = if (std.mem.eql(u8, kind, "transition"))
        "(() => {" ++
        "  const target = document.getElementById('target');" ++
        "  const other = document.getElementById('other');" ++
        "  if (!target || !other) return false;" ++
        "  getComputedStyle(target).clipPath;" ++
        "  target.style.transition = 'clip-path 100s -50s linear';" ++
        "  target.style.clipPath = 'inset(1000px)';" ++
        "  for (let i = 0; i < 20; i++) {" ++
        "    other.style.width = i + 'px';" ++
        "    other.getBoundingClientRect();" ++
        "    if (getComputedStyle(target).clipPath !== 'inset(500px)') return false;" ++
        "  }" ++
        "  return true;" ++
        "})()"
    else
        "(() => {" ++
        "  const target = document.getElementById('target');" ++
        "  const other = document.getElementById('other');" ++
        "  if (!target || !other) return false;" ++
        "  getComputedStyle(target).clipPath;" ++
        "  target.style.animation = 'clip 100s -50s linear';" ++
        "  for (let i = 0; i < 20; i++) {" ++
        "    other.style.width = i + 'px';" ++
        "    other.getBoundingClientRect();" ++
        "    if (getComputedStyle(target).clipPath !== 'inset(500px)') return false;" ++
        "  }" ++
        "  return true;" ++
        "})()";

    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const transitions_html = readLocalFileAlloc(alloc, "e2e/html/css-transitions.html") orelse {
        std.debug.print("[e2e_css_transitions] failed to read e2e/html/css-transitions.html\n", .{});
        return false;
    };
    defer alloc.free(transitions_html);

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[e2e_css_transitions] launch failed\n", .{});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "transition keeps its sampled time across synchronous style changes")) {
        const ok = runSampledTimeCase(*client, "transition");
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "transition keeps its sampled time across synchronous style changes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "animation keeps its sampled time across synchronous style changes")) {
        const ok = runSampledTimeCase(*client, "animation");
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "animation keeps its sampled time across synchronous style changes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a transition interpolates instead of jumping to its target")) {
        const ok = client.setContent(transitions_html) && client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  const rgb = (v) => { const m = v.match(/rgba?\\(([^)]+)\\)/); return m ? m[1].split(',').map(p => Number(p.trim())) : null; };" ++
            "  const out = [];" ++
            "  globalThis.__ksGo();" ++
            "  out.push(globalThis.__ksBg());" ++
            "  for (let i = 0; i < 3; i++) { await wait(250); out.push(globalThis.__ksBg()); }" ++
            "  const ch = out.map(rgb);" ++
            "  if (!ch[0] || ch[0][0] !== 255 || ch[0][1] !== 0 || ch[0][2] !== 0) return false;" ++
            "  for (let i = 1; i < ch.length; i++) {" ++
            "    const c = ch[i]; const p = ch[i - 1];" ++
            "    if (!c || c[1] !== 0) return false;" ++
            "    if (!(c[0] > 0 && c[0] < 255 && c[2] > 0 && c[2] < 255)) return false;" ++
            "    if (!(c[0] < p[0])) return false;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "a transition interpolates instead of jumping to its target",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "transition events fire on the clock, not all at once")) {
        const ok = client.setContent(transitions_html) && client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksGo();" ++
            "  await wait(400);" ++
            "  const early = globalThis.__ksLog.slice();" ++
            "  await wait(2200);" ++
            "  const late = globalThis.__ksLog.slice();" ++
            "  if (!early.includes('transitionrun:background-color:0')) return false;" ++
            "  if (!early.includes('transitionstart:background-color:0')) return false;" ++
            "  if (early.some((e) => e.startsWith('transitionend'))) return false;" ++
            "  if (!late.includes('transitionend:background-color:2')) return false;" ++
            "  if (!late.includes('transitionend:opacity:2')) return false;" ++
            "  const bg = late.filter((e) => e.endsWith(':background-color:0') || e.startsWith('transitionend:background-color'));" ++
            "  return bg.length === 3 && bg[0] === 'transitionrun:background-color:0' && bg[1] === 'transitionstart:background-color:0' && bg[2] === 'transitionend:background-color:2';" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "transition events fire on the clock, not all at once",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a once transition handler can start the next transition after mutating")) {
        const html =
            "<!doctype html><style>\n" ++
            "  #box { width: 100px; transition: width 50ms linear }\n" ++
            "  #box.go { width: 200px }\n" ++
            "</style><div id=\"box\"></div>";
        const ok = client.setContent(html) && client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const log = [];" ++
            "  let step = 0;" ++
            "  const next = () => {" ++
            "    log.push(++step);" ++
            "    box.classList.toggle('go');" ++
            "    if (step < 4) box.addEventListener('transitionend', next, { once: true });" ++
            "  };" ++
            "  box.addEventListener('transitionend', next, { once: true });" ++
            "  box.classList.add('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 1500));" ++
            "  return log.length === 4 && log[0] === 1 && log[1] === 2 && log[2] === 3 && log[3] === 4;" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "a once transition handler can start the next transition after mutating",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a retargeted transition cancels the run it replaced")) {
        const ok = client.setContent(transitions_html) && client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksGo();" ++
            "  await wait(400);" ++
            "  globalThis.__ksLog.length = 0;" ++
            "  globalThis.__ksRetarget();" ++
            "  await wait(400);" ++
            "  const log = globalThis.__ksLog.slice().filter((e) => e.includes(':background-color:'));" ++
            "  if (!log[0] || !log[0].startsWith('transitioncancel:background-color:')) return false;" ++
            "  if (log[1] !== 'transitionrun:background-color:0' || log[2] !== 'transitionstart:background-color:0') return false;" ++
            "  const cancelled = Number(log[0].split(':')[2]);" ++
            "  return cancelled > 0 && cancelled < 2;" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "a retargeted transition cancels the run it replaced",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "transition-property: all covers whatever actually changed")) {
        let ok = false;
        if (client.setContent(transitions_html)) {
            const kicked = client.evalTrue(
                "(() => {" ++
                "  window.__ksAllRes = null;" ++
                "  (async () => {" ++
                "    const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
                "    globalThis.__ksAllGo();" ++
                "    await wait(600);" ++
                "    const mid = parseFloat(globalThis.__ksAllHeight());" ++
                "    await wait(2000);" ++
                "    const end = parseFloat(globalThis.__ksAllHeight());" ++
                "    const log = globalThis.__ksAllLog.slice();" ++
                "    window.__ksAllRes = (mid > 50 && mid < 150 && end === 150 && " ++
                "      log.includes('transitionrun:height:0') && log.includes('transitionend:height:2'));" ++
                "  })();" ++
                "  return true;" ++
                "})()",
            );
            if (kicked && client.waitForEvalTrue("window.__ksAllRes !== null", 10000)) {
                ok = client.evalTrue("window.__ksAllRes === true");
            }
        }
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "transition-property: all covers whatever actually changed",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a property with no transition still applies immediately")) {
        const ok = client.setContent(transitions_html) && client.evalTrue(
            "(() => {" ++
            "  globalThis.__ksPlainGo();" ++
            "  return String(getComputedStyle(document.getElementById('plain')).backgroundColor) === 'rgb(4, 5, 6)';" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "a property with no transition still applies immediately",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a transition still fires while the page mutates nonstop")) {
        const ok = client.setContent(transitions_html) && client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksStormStart();" ++
            "  await wait(100);" ++
            "  globalThis.__ksGo();" ++
            "  await wait(400);" ++
            "  const early = globalThis.__ksLog.slice();" ++
            "  await wait(2200);" ++
            "  const late = globalThis.__ksLog.slice();" ++
            "  globalThis.__ksStormStop();" ++
            "  const ticks = globalThis.__ksStormN | 0;" ++
            "  return ticks > 20 && early.includes('transitionrun:background-color:0') && late.includes('transitionend:background-color:2');" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "a transition still fires while the page mutates nonstop",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the first transition listener at module top level does not throw")) {
        const html =
            "<!doctype html><style>\n" ++
            "  #box { width: 100px; transition: width 50ms linear }\n" ++
            "  #box.go { width: 200px }\n" ++
            "</style><div id=\"box\"></div>\n" ++
            "<script type=\"module\">\n" ++
            "  globalThis.__ksLog = [];\n" ++
            "  const box = document.getElementById('box');\n" ++
            "  try {\n" ++
            "    box.addEventListener('transitionend', (e) => {\n" ++
            "      globalThis.__ksLog.push('transitionend:' + e.propertyName);\n" ++
            "    });\n" ++
            "    box.addEventListener('animationend', () => {});\n" ++
            "    box.classList.add('go');\n" ++
            "    globalThis.__ksModuleThrew = null;\n" ++
            "  } catch (e) {\n" ++
            "    globalThis.__ksModuleThrew = e.message;\n" ++
            "  }\n" ++
            "</script>";
        const ok = client.setContent(html) && client.evalTrue(
            "(async () => {" ++
            "  await new Promise((resolve) => setTimeout(resolve, 100));" ++
            "  document.getElementById('box').classList.remove('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 600));" ++
            "  return globalThis.__ksModuleThrew === null && " ++
            "    globalThis.__ksLog.length === 1 && globalThis.__ksLog[0] === 'transitionend:width';" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "the first transition listener at module top level does not throw",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "animationcancel reaches listener and IDL handlers")) {
        const html =
            "<!DOCTYPE html><style>\n" ++
            "  @keyframes fade { from { opacity: 0 } to { opacity: 1 } }\n" ++
            "  #box.go { animation: 10s linear fade }\n" ++
            "</style><div id=\"box\"></div>";
        const ok = client.setContent(html) && client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const events = [];" ++
            "  box.addEventListener('animationcancel', () => events.push('listener'));" ++
            "  box.onanimationcancel = () => events.push('idl');" ++
            "  box.classList.add('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 100));" ++
            "  box.classList.remove('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 100));" ++
            "  return events.length === 2 && events[0] === 'listener' && events[1] === 'idl';" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "animationcancel reaches listener and IDL handlers",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "CSS events use captured constructors and the animation clock")) {
        const html =
            "<!DOCTYPE html><style>\n" ++
            "  @keyframes fade { from { opacity: 0 } to { opacity: 1 } }\n" ++
            "  #box { opacity: 0; width: 10px; transition: width 100ms linear }\n" ++
            "  #box.go { animation: 100ms linear 0s 1 normal both fade; width: 20px }\n" ++
            "</style><div id=\"box\"></div>";
        const ok = client.setContent(html) && client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const NativeAnimationEvent = AnimationEvent;" ++
            "  const NativeTransitionEvent = TransitionEvent;" ++
            "  globalThis.__ksAnimationLog = [];" ++
            "  globalThis.__ksTransitionEventIsNative = false;" ++
            "  for (const type of ['animationstart', 'animationend']) {" ++
            "    box.addEventListener(type, (event) => {" ++
            "      globalThis.__ksAnimationLog.push({" ++
            "        type: event.type," ++
            "        name: event.animationName," ++
            "        elapsed: event.elapsedTime," ++
            "        instance: event instanceof NativeAnimationEvent," ++
            "        trusted: event.isTrusted," ++
            "      });" ++
            "    });" ++
            "  }" ++
            "  box.addEventListener('transitionend', (event) => {" ++
            "    globalThis.__ksTransitionEventIsNative = event instanceof NativeTransitionEvent;" ++
            "  });" ++
            "  globalThis.AnimationEvent = class {};" ++
            "  globalThis.TransitionEvent = class {};" ++
            "  getComputedStyle(box).width;" ++
            "  box.classList.add('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 250));" ++
            "  const evs = globalThis.__ksAnimationLog;" ++
            "  if (evs.length !== 2 || evs[0].type !== 'animationstart' || evs[1].type !== 'animationend') return false;" ++
            "  if (!evs.every((e) => e.name === 'fade' && e.instance && e.trusted)) return false;" ++
            "  if (Math.abs(evs[1].elapsed - 0.1) > 1e-5) return false;" ++
            "  return globalThis.__ksTransitionEventIsNative === true;" ++
            "})()",
        );
        checkCase(
            "e2e_css_transitions",
            *passed,
            *failed,
            "CSS events use captured constructors and the animation clock",
            ok,
        );
    }

    std.debug.print("[e2e_css_transitions] summary: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0;
}
