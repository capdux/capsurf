import { CdpClient, checkCase, shouldRunCase } from "./batch65_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_trusted_events] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page code cannot forge or preserve trusted events")) {
        const set_ok = client.setContent("<button id=\"button\">click</button><form id=\"form\"></form>");

        const forged_ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  let symbolReads = 0;" ++
            "  const init = new Proxy({}, {" ++
            "    get(target, key, receiver) {" ++
            "      if (typeof key === 'symbol') { symbolReads++; return true; }" ++
            "      return Reflect.get(target, key, receiver);" ++
            "    }" ++
            "  });" ++
            "  const event = new Event('forged', init);" ++
            "  document.body.dispatchEvent(event);" ++
            "  return event.isTrusted === false && symbolReads === 0;" ++
            "})()",
        );

        const setup_click_ok = forged_ok && client.evalTrue(
            "(() => {" ++
            "  const button = document.querySelector('#button');" ++
            "  window.trustedClick = null;" ++
            "  window.interceptedClickTrust = [];" ++
            "  button.addEventListener('click', (event) => {" ++
            "    window.trustedClick = event;" ++
            "    event._inFlight = false;" ++
            "    try {" ++
            "      document.body.dispatchEvent(event);" ++
            "    } catch (error) {" ++
            "      window.reentrantDispatchError = error.name;" ++
            "    }" ++
            "    window.trustedAfterReentrantAttempt = event.isTrusted;" ++
            "  }, { once: true });" ++
            "  button.dispatchEvent = (event) => {" ++
            "    window.interceptedClickTrust.push(event.isTrusted);" ++
            "    return true;" ++
            "  };" ++
            "  return true;" ++
            "})()",
        );

        const clicked_ok = setup_click_ok && client.clickSelector("#button");

        const click_ok = clicked_ok && client.evalTrue(
            "(() => {" ++
            "  const button = document.querySelector('#button');" ++
            "  delete button.dispatchEvent;" ++
            "  const event = window.trustedClick;" ++
            "  if (!event) return false;" ++
            "  const initiallyTrusted = event.isTrusted;" ++
            "  let trustedDuringRedispatch = null;" ++
            "  document.body.addEventListener('click', (redispatched) => {" ++
            "    trustedDuringRedispatch = redispatched.isTrusted;" ++
            "  }, { once: true });" ++
            "  document.body.dispatchEvent(event);" ++
            "  const intercepted = window.interceptedClickTrust;" ++
            "  return initiallyTrusted === true" ++
            "    && trustedDuringRedispatch === false" ++
            "    && event.isTrusted === false" ++
            "    && window.reentrantDispatchError === 'InvalidStateError'" ++
            "    && window.trustedAfterReentrantAttempt === true" ++
            "    && intercepted.length > 0" ++
            "    && intercepted.every((t) => !t);" ++
            "})()",
        );

        const exceptional_ok = click_ok && client.evalTrue(
            "(() => {" ++
            "  const event = new MouseEvent('exceptional');" ++
            "  Object.defineProperty(event, 'relatedTarget', {" ++
            "    configurable: true," ++
            "    get() { throw new Error('blocked relatedTarget read'); }" ++
            "  });" ++
            "  let firstError = '';" ++
            "  try {" ++
            "    document.body.dispatchEvent(event);" ++
            "  } catch (error) {" ++
            "    firstError = error.message;" ++
            "  }" ++
            "  Object.defineProperty(event, 'relatedTarget', { configurable: true, value: null });" ++
            "  const redispatchResult = document.body.dispatchEvent(event);" ++
            "  return firstError === 'blocked relatedTarget read' && redispatchResult === true;" ++
            "})()",
        );

        const reentrancy_ok = exceptional_ok && client.evalTrue(
            "(() => {" ++
            "  const event = new Event('locked');" ++
            "  const body = document.body;" ++
            "  const originalId = body._id;" ++
            "  let listenerCalls = 0;" ++
            "  let nestedError = '';" ++
            "  let targetNestedError = '';" ++
            "  document.body.addEventListener('locked', () => { listenerCalls++; }, { once: true });" ++
            "  Object.defineProperty(event, 'relatedTarget', {" ++
            "    configurable: true," ++
            "    get() {" ++
            "      try { document.body.dispatchEvent(event); } catch (error) { nestedError = error.name; }" ++
            "      return null;" ++
            "    }" ++
            "  });" ++
            "  Object.defineProperty(event, 'defaultPrevented', { configurable: true, get: () => true });" ++
            "  Object.defineProperty(event, '_defaultPrevented', { configurable: true, get: () => true });" ++
            "  Object.defineProperty(body, '_id', {" ++
            "    configurable: true," ++
            "    get() {" ++
            "      try { body.dispatchEvent(event); } catch (error) { targetNestedError = error.name; }" ++
            "      return originalId;" ++
            "    }" ++
            "  });" ++
            "  let dispatchResult = false;" ++
            "  try {" ++
            "    dispatchResult = body.dispatchEvent(event);" ++
            "  } finally {" ++
            "    Object.defineProperty(body, '_id', { configurable: true, value: originalId, writable: true });" ++
            "  }" ++
            "  return dispatchResult === true && listenerCalls === 1 && nestedError === 'InvalidStateError' && targetNestedError === 'InvalidStateError';" ++
            "})()",
        );

        const reset_ok = reentrancy_ok && client.evalTrue(
            "(() => {" ++
            "  const form = document.querySelector('#form');" ++
            "  let event = null;" ++
            "  let intercepted = false;" ++
            "  form.addEventListener('reset', (resetEvent) => { event = resetEvent; }, { once: true });" ++
            "  form.dispatchEvent = () => { intercepted = true; return true; };" ++
            "  form.reset();" ++
            "  delete form.dispatchEvent;" ++
            "  const initiallyTrusted = event.isTrusted;" ++
            "  form.dispatchEvent(event);" ++
            "  return initiallyTrusted === true && intercepted === false && event.isTrusted === false;" ++
            "})()",
        );

        const forged_type_ok = reset_ok && client.evalTrue(
            "(() => {" ++
            "  const form = document.querySelector('#form');" ++
            "  const descriptor = Object.getOwnPropertyDescriptor(Event.prototype, 'type');" ++
            "  let forgedListenerCalled = false;" ++
            "  let resetListenerCalled = false;" ++
            "  form.addEventListener('forged-reset', () => { forgedListenerCalled = true; });" ++
            "  form.addEventListener('reset', () => { resetListenerCalled = true; }, { once: true });" ++
            "  Object.defineProperty(Event.prototype, 'type', { configurable: true, get: () => 'forged-reset' });" ++
            "  try { form.reset(); } finally { Object.defineProperty(Event.prototype, 'type', descriptor); }" ++
            "  return forgedListenerCalled === false && resetListenerCalled === true;" ++
            "})()",
        );

        const borrowed_reset_ok = forged_type_ok && client.evalTrue(
            "(() => {" ++
            "  const button = document.querySelector('#button');" ++
            "  let listenerCalled = false;" ++
            "  button.addEventListener('reset', () => { listenerCalled = true; });" ++
            "  let errorName = '';" ++
            "  try { HTMLFormElement.prototype.reset.call(button); } catch (error) { errorName = error.name; }" ++
            "  return errorName === 'TypeError' && listenerCalled === false;" ++
            "})()",
        );

        const namespaced_reset_ok = borrowed_reset_ok && client.evalTrue(
            "(() => {" ++
            "  const form = document.createElementNS('urn:example', 'form');" ++
            "  let listenerCalled = false;" ++
            "  form.addEventListener('reset', () => { listenerCalled = true; });" ++
            "  let errorName = '';" ++
            "  try { HTMLFormElement.prototype.reset.call(form); } catch (error) { errorName = error.name; }" ++
            "  return errorName === 'TypeError' && listenerCalled === false;" ++
            "})()",
        );

        const spoofed_target_ok = namespaced_reset_ok && client.evalTrue(
            "(() => {" ++
            "  const button = document.querySelector('#button');" ++
            "  const form = document.querySelector('#form');" ++
            "  const originalId = form._id;" ++
            "  let victimTriggered = false;" ++
            "  button.addEventListener('reset', () => { victimTriggered = true; });" ++
            "  form._id = button._id;" ++
            "  let errorName = '';" ++
            "  try { form.reset(); } catch (error) { errorName = error.name; } finally { form._id = originalId; }" ++
            "  return errorName === 'TypeError' && victimTriggered === false;" ++
            "})()",
        );

        checkCase(
            "e2e_trusted_events",
            *passed,
            *failed,
            "page code cannot forge or preserve trusted events",
            spoofed_target_ok,
        );
    }

    std.debug.print("[e2e_trusted_events] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
