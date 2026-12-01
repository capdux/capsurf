import { CdpClient, checkCase, shouldRunCase } from "./batch94_helpers";

const PROBES_HTML: []const u8 =
    "<script>" ++
    "  const mk = () => { const d = document.createElement('div'); document.body.appendChild(d); return d; };" ++
    "  const probe = (kf, opts, t) => {" ++
    "    const el = mk(); const a = el.animate(kf, opts); a.pause(); a.currentTime = t;" ++
    "    const cs = getComputedStyle(el);" ++
    "    return { color: cs.color, opacity: cs.opacity, width: cs.width, ps: a.playState, ct: a.currentTime," ++
    "      prog: a.effect.getComputedTiming().progress };" ++
    "  };" ++
    "  window.__probes = {" ++
    "    xlike: probe({ color: ['#4a8e2c', '#c3d1f0'], transform: ['rotate(0deg)', 'rotate(217deg)']," ++
    "      easing: 'cubic-bezier(0.25,0.1,0.6,0.9)' }, 4096, 2050)," ++
    "    opacityMid: probe([{ opacity: 0 }, { opacity: 1 }], { duration: 1000, easing: 'ease-in' }, 300)," ++
    "    widthKeyframes: probe([{ width: '10px' }, { width: '50px', offset: 0.25 }, { width: '110px' }], 1000, 500)," ++
    "    beforeNoFill: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500 }, 100)," ++
    "    beforeBackwards: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500, fill: 'backwards' }, 100)," ++
    "    alternate: probe({ opacity: [0, 1] }, { duration: 1000, iterations: 3, direction: 'alternate' }, 1250)," ++
    "    afterForwards: probe({ opacity: [0, 1] }, { duration: 1000, fill: 'forwards' }, 5000)," ++
    "  };" ++
    "</script>";

fn runEffectTargetCase(client: *CdpClient, mutation: []const u8, next_opacity: []const u8): bool {
    if (!client.setContent("<div id=old></div><div id=new></div>")) return false;
    let buf: [2048]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &buf,
        "(() => {{" ++
        "  const oldTarget = document.getElementById('old');" ++
        "  const newTarget = document.getElementById('new');" ++
        "  if (!oldTarget || !newTarget) return false;" ++
        "  const keyframes = [{{ opacity: 0.2 }}, {{ opacity: 0.8 }}];" ++
        "  const animation = oldTarget.animate(keyframes, {{ duration: 1000 }});" ++
        "  animation.pause();" ++
        "  animation.currentTime = 500;" ++
        "  const before = getComputedStyle(oldTarget).opacity;" ++
        "  const effect = animation.effect;" ++
        "  if (!(effect instanceof KeyframeEffect)) return false;" ++
        "  const mut = '{s}';" ++
        "  if (mut === 'clear-effect') animation.effect = null;" ++
        "  else if (mut === 'clear-target') effect.target = null;" ++
        "  else if (mut === 'retarget') effect.target = newTarget;" ++
        "  else if (mut === 'replace') animation.effect = new KeyframeEffect(newTarget, keyframes, {{ duration: 1000 }});" ++
        "  return before === '0.5'" ++
        "    && getComputedStyle(oldTarget).opacity === '1'" ++
        "    && getComputedStyle(newTarget).opacity === '{s}';" ++
        "}})()",
        .{ mutation, next_opacity },
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_web_animations] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "paused-animations-compute-the-values-chrome-computes")) {
        const set_ok = client.setContent(PROBES_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const g = window.__probes;" ++
            "  if (!g) return false;" ++
            "  const closeTo = (a, b) => typeof a === 'number' && Math.abs(a - b) < 1e-6;" ++
            "  return g.xlike.color === 'rgb(144, 180, 157)' && g.xlike.opacity === '1' && typeof g.xlike.width === 'string' && g.xlike.ps === 'paused' && g.xlike.ct === 2050 && g.xlike.prog === 0.50048828125" ++
            "    && g.opacityMid.color === 'rgb(0, 0, 0)' && g.opacityMid.opacity === '0.129577' && typeof g.opacityMid.width === 'string' && g.opacityMid.ps === 'paused' && g.opacityMid.ct === 300 && closeTo(g.opacityMid.prog, 0.12957676074547098)" ++
            "    && g.widthKeyframes.color === 'rgb(0, 0, 0)' && g.widthKeyframes.opacity === '1' && g.widthKeyframes.width === '70px' && g.widthKeyframes.ps === 'paused' && g.widthKeyframes.ct === 500 && g.widthKeyframes.prog === 0.5" ++
            "    && g.beforeNoFill.color === 'rgb(0, 0, 0)' && g.beforeNoFill.opacity === '1' && typeof g.beforeNoFill.width === 'string' && g.beforeNoFill.ps === 'paused' && g.beforeNoFill.ct === 100 && g.beforeNoFill.prog === null" ++
            "    && g.beforeBackwards.color === 'rgb(0, 0, 0)' && g.beforeBackwards.opacity === '0.2' && typeof g.beforeBackwards.width === 'string' && g.beforeBackwards.ps === 'paused' && g.beforeBackwards.ct === 100 && g.beforeBackwards.prog === 0" ++
            "    && g.alternate.color === 'rgb(0, 0, 0)' && g.alternate.opacity === '0.75' && typeof g.alternate.width === 'string' && g.alternate.ps === 'paused' && g.alternate.ct === 1250 && g.alternate.prog === 0.75" ++
            "    && g.afterForwards.color === 'rgb(0, 0, 0)' && g.afterForwards.opacity === '1' && typeof g.afterForwards.width === 'string' && g.afterForwards.ps === 'paused' && g.afterForwards.ct === 5000 && g.afterForwards.prog === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_web_animations",
            *passed,
            *failed,
            "paused-animations-compute-the-values-chrome-computes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-boa-run-caller-sees-the-same-values")) {
        const set_ok = client.setContent("<div id=t>x</div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const a = el.animate({ color: ['#4a8e2c', '#c3d1f0'], transform: ['rotate(0deg)', 'rotate(217deg)'], easing: 'cubic-bezier(0.25,0.1,0.6,0.9)' }, 4096);" ++
            "  a.pause(); a.currentTime = 2050;" ++
            "  const color = getComputedStyle(el).color;" ++
            "  a.cancel();" ++
            "  return color === 'rgb(144, 180, 157)' && getComputedStyle(el).color === 'rgb(0, 0, 0)' && el.getAnimations().length === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_web_animations",
            *passed,
            *failed,
            "a-boa-run-caller-sees-the-same-values",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-running-animation-advances-finishes-and-lets-go-of-its-effect")) {
        const set_ok = client.setContent("<div id=t>x</div>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const events = [];" ++
            "  const a = el.animate([{ opacity: 0 }, { opacity: 1 }], 300);" ++
            "  a.onfinish = (e) => events.push('finish:' + e.currentTime);" ++
            "  const listed = document.getAnimations().length;" ++
            "  const s0 = a.playState;" ++
            "  await new Promise((r) => setTimeout(r, 100));" ++
            "  const mid = Number(getComputedStyle(el).opacity);" ++
            "  const resolved = await a.finished;" ++
            "  await new Promise((r) => setTimeout(r, 0));" ++
            "  const s1 = a.playState;" ++
            "  return listed === 1 && s0 === 'running' && s1 === 'finished'" ++
            "    && mid > 0 && mid < 1 && resolved === a" ++
            "    && events.length === 1 && events[0] === 'finish:300'" ++
            "    && getComputedStyle(el).opacity === '1' && a.currentTime === 300 && el.getAnimations().length === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_web_animations",
            *passed,
            *failed,
            "a-running-animation-advances-finishes-and-lets-go-of-its-effect",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "bad-timing-and-keyframes-throw-what-chrome-throws")) {
        const set_ok = client.setContent("<div id=t>x</div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const name = (f) => { try { f(); return 'ok'; } catch (e) { return typeof e === 'object' && e !== null ? String(Reflect.get(e, 'name')) : String(e); } };" ++
            "  return name(() => el.animate({ opacity: [0, 1] }, { duration: 100, easing: 'bogus' })) === 'TypeError'" ++
            "    && name(() => el.animate({ opacity: [0, 1] }, { duration: -1 })) === 'TypeError'" ++
            "    && name(() => el.animate([{ opacity: 0, offset: 0.8 }, { opacity: 1, offset: 0.2 }], 100)) === 'TypeError'" ++
            "    && name(() => Reflect.apply(el.animate, el, [{ opacity: [0, 1] }, { duration: 100, fill: 'sideways' }])) === 'TypeError'" ++
            "    && name(() => el.animate({ opacity: [0, 1] }, { duration: 100, easing: 'steps(4, end)' })) === 'ok';" ++
            "})()",
        );
        checkCase(
            "e2e_web_animations",
            *passed,
            *failed,
            "bad-timing-and-keyframes-throw-what-chrome-throws",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "animation-effect-null-clears-the-old-target")) {
        const ok = runEffectTargetCase(*client, "clear-effect", "1");
        checkCase("e2e_web_animations", *passed, *failed, "animation-effect-null-clears-the-old-target", ok);
    }

    if (shouldRunCase(case_filter, "keyframeeffect-target-null-clears-the-old-target")) {
        const ok = runEffectTargetCase(*client, "clear-target", "1");
        checkCase("e2e_web_animations", *passed, *failed, "keyframeeffect-target-null-clears-the-old-target", ok);
    }

    if (shouldRunCase(case_filter, "retargeting-keyframeeffect-target-moves-the-effect-to-the-new-target")) {
        const ok = runEffectTargetCase(*client, "retarget", "0.5");
        checkCase("e2e_web_animations", *passed, *failed, "retargeting-keyframeeffect-target-moves-the-effect-to-the-new-target", ok);
    }

    if (shouldRunCase(case_filter, "replacing-animation-effect-moves-the-effect-to-the-new-target")) {
        const ok = runEffectTargetCase(*client, "replace", "0.5");
        checkCase("e2e_web_animations", *passed, *failed, "replacing-animation-effect-moves-the-effect-to-the-new-target", ok);
    }

    std.debug.print("[e2e_web_animations] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
