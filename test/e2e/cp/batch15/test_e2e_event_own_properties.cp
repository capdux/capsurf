import { CdpClient, checkCase, shouldRunCase } from "./batch15_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_event_own_properties] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: events have no own properties but isTrusted
    if (shouldRunCase(case_filter, "events-own-properties-istrusted")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var events = [" ++
            "      new Event('x')," ++
            "      new CustomEvent('x', { detail: 1 })," ++
            "      new MouseEvent('click', { clientX: 5, relatedTarget: document.body })," ++
            "      new PointerEvent('pointerdown', { pointerId: 2 })," ++
            "      new KeyboardEvent('keydown', { key: 'a' })," ++
            "      new MessageEvent('message', { data: 1 })," ++
            "      new FocusEvent('focus')," ++
            "    ];" ++
            "    var ev = events[2];" ++
            "    var illegal = null;" ++
            "    try { Object.getOwnPropertyDescriptor(MouseEvent.prototype, 'clientX').get.call(new Event('x')); }" ++
            "    catch (e) { illegal = e.constructor.name; }" ++
            "    var dispatched = [];" ++
            "    document.body.addEventListener('click', function (e) {" ++
            "      dispatched.push(e.eventPhase, e.currentTarget === document.body, e.relatedTarget === document.body);" ++
            "      e.stopPropagation();" ++
            "    });" ++
            "    document.body.dispatchEvent(new MouseEvent('click', { bubbles: true, relatedTarget: document.body }));" ++
            "    var rejectionErrors = [undefined, {}, { promise: 1 }, { promise: null }].map(function (init) {" ++
            "      try { new PromiseRejectionEvent('x', init); return 'none'; } catch (e) { return e.constructor.name; }" ++
            "    });" ++
            "    var promise = Promise.resolve();" ++
            "    var motion = new DeviceMotionEvent('x', { acceleration: { x: 1 }, rotationRate: { gamma: 2 } });" ++
            "    var motionErrors = [" ++
            "      function () { new DeviceMotionEventAcceleration(); }," ++
            "      function () { new DeviceMotionEvent('x', { acceleration: { x: NaN } }); }," ++
            "    ].map(function (f) { try { f(); return 'none'; } catch (e) { return e.constructor.name; } });" ++
            "    globalThis.__eventReport = JSON.stringify({" ++
            "      motion: [motion.acceleration instanceof DeviceMotionEventAcceleration," ++
            "        motion.acceleration.x, motion.acceleration.y, motion.rotationRate.gamma, motion.rotationRate.alpha," ++
            "        motion.accelerationIncludingGravity, Object.keys(motion.acceleration)].concat(motionErrors)," ++
            "      rejection: rejectionErrors.concat(new PromiseRejectionEvent('x', { promise: promise }).promise === promise)," ++
            "      ownKeys: events.map(function (e) { return Object.keys(e); })," ++
            "      forIn: (function () { var k = []; for (var p in ev) if (p.charAt(0) === '_') k.push(p); return k; })()," ++
            "      json: JSON.stringify(ev)," ++
            "      values: [ev.clientX, ev.x, ev.pageX, ev.relatedTarget === document.body, events[4].keyCode, events[1].detail," ++
            "        new PointerEvent('x', { persistentDeviceId: 3 }).persistentDeviceId," ++
            "        new WheelEvent('x', { momentum: true }).momentum, new WheelEvent('x').momentum]," ++
            "      illegal: illegal," ++
            "      dispatched: dispatched," ++
            "      afterDispatch: [ev.eventPhase, ev.cancelBubble, ev.composedPath().length]," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__eventReport || 'null');" ++
            "  if (!r) return false;" ++
            "  const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);" ++
            "  return (" ++
            "    eq(r.motion, [true, 1, null, 2, null, null, [], 'TypeError', 'TypeError']) &&" ++
            "    eq(r.rejection, ['TypeError', 'TypeError', 'TypeError', 'TypeError', true]) &&" ++
            "    eq(r.ownKeys, Array(7).fill(['isTrusted'])) &&" ++
            "    eq(r.forIn, []) &&" ++
            "    r.json === '{\"isTrusted\":false}' &&" ++
            "    eq(r.values, [5, 5, 5, true, 65, 1, 3, true, false]) &&" ++
            "    r.illegal === 'TypeError' &&" ++
            "    eq(r.dispatched, [2, true, true]) &&" ++
            "    eq(r.afterDispatch, [0, false, 0])" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_event_own_properties",
            *passed,
            *failed,
            "events-own-properties-istrusted",
            ok,
        );
    }

    std.debug.print(
        "[e2e_event_own_properties] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
