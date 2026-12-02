import { CdpClient, checkCase, shouldRunCase } from "./batch31_helpers";

const EVENT_HANDLER_IDL_HTML =
    "<div id=\"d\">x</div>" ++
    "<p id=\"status\">init</p>" ++
    "<script>(function () {" ++
    "  var report = {};" ++
    "  var docFired = 0;" ++
    "  document.onclick = function () { docFired++; };" ++
    "  document.dispatchEvent(new Event(\"click\"));" ++
    "  report.documentHandlerFired = docFired === 1;" ++
    "  var winFired = 0;" ++
    "  window.onstorage = function () { winFired++; };" ++
    "  window.dispatchEvent(new Event(\"storage\"));" ++
    "  report.windowHandlerFired = winFired === 1;" ++
    "  var wd = Object.getOwnPropertyDescriptor(window, \"onstorage\");" ++
    "  report.windowOwnAccessor = !!wd && typeof wd.get === \"function\" && wd.get.name === \"get onstorage\";" ++
    "  report.windowProtoClean = !Object.prototype.hasOwnProperty.call(Window.prototype, \"onclick\");" ++
    "  function holderDesc(name) {" ++
    "    var p = HTMLElement.prototype;" ++
    "    var d = null;" ++
    "    while (p && !d) {" ++
    "      d = Object.getOwnPropertyDescriptor(p, name);" ++
    "      if (!d) p = Object.getPrototypeOf(p);" ++
    "    }" ++
    "    return { proto: p, desc: d };" ++
    "  }" ++
    "  var onclick = holderDesc(\"onclick\");" ++
    "  report.elementGetterName = !!onclick.desc && onclick.desc.get.name === \"get onclick\";" ++
    "  var threw = false;" ++
    "  try { onclick.desc.get.call(onclick.proto); } catch (e) { threw = e instanceof TypeError; }" ++
    "  report.elementBrandThrows = threw;" ++
    "  var enter = holderDesc(\"onmouseenter\");" ++
    "  report.lenientUndefined = enter.desc.get.call(enter.proto) === undefined;" ++
    "  var el = document.getElementById(\"d\");" ++
    "  var elFired = 0;" ++
    "  el.onclick = function () { elFired++; };" ++
    "  el.dispatchEvent(new Event(\"click\"));" ++
    "  report.elementHandlerFired = elFired === 1;" ++
    "  var f = function () {};" ++
    "  document.body.onafterprint = f;" ++
    "  report.bodyForwardsAfterprint = window.onafterprint === f;" ++
    "  var g = function () {};" ++
    "  window.onafterprint = g;" ++
    "  report.bodyReadsWindowState = document.body.onafterprint === g;" ++
    "  var arrow = () => 0;" ++
    "  window.onblur = arrow;" ++
    "  report.arrowHandlerIdentity = window.onblur === arrow && document.body.onblur === arrow;" ++
    "  var compiled = new Function(\"event\", \"return 1\");" ++
    "  window.onblur = compiled;" ++
    "  report.compiledHandlerIdentity = window.onblur === compiled;" ++
    "  window.onblur = null;" ++
    "  document.body.setAttribute(\"onresize\", \"return\");" ++
    "  report.contentAttrForwardIdentity = typeof window.onresize === \"function\" && window.onresize === document.body.onresize && window.onresize === window.onresize;" ++
    "  window.onresize = null;" ++
    "  document.body.removeAttribute(\"onresize\");" ++
    "  var onerrorRuns = 0;" ++
    "  window.onerror = function () { onerrorRuns++; throw new Error(\"nested\"); };" ++
    "  var el2 = document.getElementById(\"d\");" ++
    "  el2.addEventListener(\"click\", function () { throw new Error(\"outer\"); });" ++
    "  el2.dispatchEvent(new Event(\"click\"));" ++
    "  report.nestedOnerrorBounded = onerrorRuns <= 2;" ++
    "  window.onerror = null;" ++
    "  var ptrFired = 0;" ++
    "  window.onpointerdown = function () { ptrFired++; };" ++
    "  window.dispatchEvent(new Event(\"pointerdown\"));" ++
    "  report.windowPointerHandlerFired = ptrFired === 1;" ++
    "  globalThis.__ehReport = JSON.stringify(report);" ++
    "  document.getElementById(\"status\").textContent = \"done\";" ++
    "})();</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_event_handler_idl] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: event-handler IDL attributes: wiring, [Global] shape, brand checks
    if (shouldRunCase(case_filter, "event-handler-idl-attributes")) {
        const set_ok = client.setContent(EVENT_HANDLER_IDL_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__ehReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return r.documentHandlerFired === true" ++
            "    && r.windowHandlerFired === true" ++
            "    && r.windowOwnAccessor === true" ++
            "    && r.windowProtoClean === true" ++
            "    && r.elementGetterName === true" ++
            "    && r.elementBrandThrows === true" ++
            "    && r.lenientUndefined === true" ++
            "    && r.elementHandlerFired === true" ++
            "    && r.bodyForwardsAfterprint === true" ++
            "    && r.bodyReadsWindowState === true" ++
            "    && r.arrowHandlerIdentity === true" ++
            "    && r.compiledHandlerIdentity === true" ++
            "    && r.contentAttrForwardIdentity === true" ++
            "    && r.nestedOnerrorBounded === true" ++
            "    && r.windowPointerHandlerFired === true;" ++
            "})()",
        );
        checkCase(
            "e2e_event_handler_idl",
            *passed,
            *failed,
            "event-handler-idl-attributes",
            ok,
        );
    }

    // Case 2: EventTarget methods bridge native AbortSignal receivers
    if (shouldRunCase(case_filter, "eventtarget-methods-bridge-native-abortsignal")) {
        const set_ok = client.setContent("");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const controller = new AbortController();" ++
            "  const originalAdd = EventTarget.prototype.addEventListener;" ++
            "  const remove = EventTarget.prototype.removeEventListener;" ++
            "  let patchedCalls = 0;" ++
            "  EventTarget.prototype.addEventListener = function(type, listener, options) {" ++
            "    patchedCalls++;" ++
            "    return originalAdd.call(this, type, listener, options);" ++
            "  };" ++
            "  const add = EventTarget.prototype.addEventListener;" ++
            "  const calls = [];" ++
            "  const retained = () => { calls.push('retained'); };" ++
            "  const removed = () => { calls.push('removed'); };" ++
            "  add.call(controller.signal, 'abort', retained, { once: true });" ++
            "  add.call(controller.signal, 'abort', removed);" ++
            "  remove.call(controller.signal, 'abort', removed);" ++
            "  controller.abort();" ++
            "  let wrongReceiverThrows = false;" ++
            "  try { add.call({}, 'abort', retained); } catch { wrongReceiverThrows = true; }" ++
            "  return JSON.stringify(calls) === JSON.stringify(['retained'])" ++
            "    && patchedCalls === 3" ++
            "    && wrongReceiverThrows === true" ++
            "    && originalAdd.name === 'addEventListener'" ++
            "    && originalAdd.length === 2" ++
            "    && remove.name === 'removeEventListener'" ++
            "    && remove.length === 2;" ++
            "})()",
        );
        checkCase(
            "e2e_event_handler_idl",
            *passed,
            *failed,
            "eventtarget-methods-bridge-native-abortsignal",
            ok,
        );
    }

    // Case 3: Boa preserves V8 event accessor descriptors
    if (shouldRunCase(case_filter, "boa-preserves-v8-event-accessor-descriptors")) {
        const set_ok = client.setContent("<button id=\"target\">click</button>");
        let ok = false;
        if (set_ok) {
            const prep_ok = client.evalTrue(
                "(() => {" ++
                "  document.addEventListener('click', (event) => {" ++
                "    const descriptor = Object.getOwnPropertyDescriptor(Event.prototype, 'currentTarget');" ++
                "    globalThis.__eventDescriptorReport = {" ++
                "      getter: typeof descriptor?.get," ++
                "      hasValue: Object.prototype.hasOwnProperty.call(descriptor, 'value')," ++
                "      currentTarget: descriptor?.get?.call(event) === document," ++
                "    };" ++
                "  });" ++
                "  return true;" ++
                "})()",
            );
            if (prep_ok) {
                const coords_res = client.evaluate(
                    "(() => {" ++
                    "  const r = document.getElementById('target').getBoundingClientRect();" ++
                    "  return Math.round(r.left + r.width / 2) + ',' + Math.round(r.top + r.height / 2);" ++
                    "})()",
                ) catch "";
                let click_x: i32 = 20;
                let click_y: i32 = 15;
                if (coords_res.len > 0) {
                    defer client.alloc.free(coords_res);
                    if (val_str := std.mem.indexOf(u8, coords_res, "\"value\":\"")) {
                        const start = val_str + "\"value\":\"".len;
                        if (end := std.mem.indexOfScalarPos(u8, coords_res, start, '"')) {
                            const pair = coords_res[start..end];
                            if (comma := std.mem.indexOfScalar(u8, pair, ',')) {
                                click_x = std.fmt.parseInt(i32, pair[0..comma], 10) catch 20;
                                click_y = std.fmt.parseInt(i32, pair[comma + 1..], 10) catch 15;
                            }
                        }
                    }
                }
                if (client.clickAt(click_x, click_y)) {
                    ok = client.evalTrue(
                        "(() => {" ++
                        "  const r = globalThis.__eventDescriptorReport;" ++
                        "  return !!r && r.getter === 'function' && r.hasValue === false && r.currentTarget === true;" ++
                        "})()",
                    );
                }
            }
        }
        checkCase(
            "e2e_event_handler_idl",
            *passed,
            *failed,
            "boa-preserves-v8-event-accessor-descriptors",
            ok,
        );
    }

    std.debug.print("[e2e_event_handler_idl] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
