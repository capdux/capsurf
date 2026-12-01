import { CdpClient, checkCase, extractJsonInt, shouldRunCase } from "./batch64_helpers";

fn getWakesFired(alloc: std.mem.Allocator, client: *CdpClient): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer alloc.free(res);
    const tw_pos = std.mem.indexOf(u8, res, "\"timerWheel\"") orelse return null;
    return extractJsonInt(res[tw_pos..], "wakesFired");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_timer_wheel] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page timers share one native wake without losing timer semantics")) {
        let ok = client.setContent("");
        if (ok) {
            const ok1 = client.evalTrue(
                "(async () => {" ++
                "  const timeoutIds = [];" ++
                "  let timeoutError = null;" ++
                "  try {" ++
                "    for (let i = 0; i < 11000; i++) {" ++
                "      timeoutIds.push(setTimeout(() => {}, 5000));" ++
                "    }" ++
                "  } catch (error) {" ++
                "    timeoutError = error.name;" ++
                "  }" ++
                "  let zeroFired = false;" ++
                "  const zeroStartedAt = Date.now();" ++
                "  await new Promise((resolve) => setTimeout(() => {" ++
                "    zeroFired = true;" ++
                "    resolve();" ++
                "  }, 0));" ++
                "  const zeroDelay = Date.now() - zeroStartedAt;" ++
                "  for (const id of timeoutIds) clearTimeout(id);" ++
                "  return timeoutError === null && zeroFired === true && zeroDelay < 1000;" ++
                "})()",
            );

            const ok2 = ok1 && client.evalTrue(
                "(() => {" ++
                "  const ids = [];" ++
                "  let errorName = null;" ++
                "  try {" ++
                "    for (let i = 0; i < 11000; i++) ids.push(setTimeout('void 0', 5000));" ++
                "  } catch (error) {" ++
                "    errorName = error.name;" ++
                "  }" ++
                "  for (const id of ids) clearTimeout(String(id));" ++
                "  return errorName === null;" ++
                "})()",
            );

            const ok3 = ok2 && client.evalTrue(
                "(() => {" ++
                "  const intervalIds = [];" ++
                "  let intervalError = null;" ++
                "  try {" ++
                "    for (let i = 0; i < 11000; i++) {" ++
                "      intervalIds.push(setInterval(() => {}, 5000));" ++
                "    }" ++
                "  } catch (error) {" ++
                "    intervalError = error.name;" ++
                "  }" ++
                "  for (const id of intervalIds) clearInterval(id);" ++
                "  return intervalError === null;" ++
                "})()",
            );

            const ok4 = ok3 && client.evalTrue(
                "(async () => {" ++
                "  const crossCleared = [];" ++
                "  const timeoutId = setTimeout(() => { crossCleared.push('timeout'); }, 0);" ++
                "  clearInterval(timeoutId);" ++
                "  const intervalId = setInterval(() => { crossCleared.push('interval'); }, 0);" ++
                "  clearTimeout(intervalId);" ++
                "  let selfClearingIntervalCalls = 0;" ++
                "  await new Promise((resolve) => {" ++
                "    const id = setInterval(() => {" ++
                "      selfClearingIntervalCalls++;" ++
                "      clearInterval(id);" ++
                "      setTimeout(resolve, 5);" ++
                "    }, 0);" ++
                "  });" ++
                "  return crossCleared.length === 0 && selfClearingIntervalCalls === 1;" ++
                "})()",
            );

            const ok5 = ok4 && client.evalTrue(
                "(async () => {" ++
                "  const startedAt = performance.now();" ++
                "  await new Promise((resolve) => setTimeout(resolve, '20'));" ++
                "  const coercedDelay = performance.now() - startedAt;" ++
                "  const originalDateNow = Date.now;" ++
                "  Date.now = () => 0;" ++
                "  let firedWithPatchedDate = false;" ++
                "  await new Promise((resolve) => setTimeout(() => {" ++
                "    firedWithPatchedDate = true;" ++
                "    resolve();" ++
                "  }, 5));" ++
                "  Date.now = originalDateNow;" ++
                "  let repeatedIntervalCalls = 0;" ++
                "  await new Promise((resolve) => {" ++
                "    const id = setInterval(() => {" ++
                "      repeatedIntervalCalls++;" ++
                "      if (repeatedIntervalCalls === 3) {" ++
                "        clearInterval(id);" ++
                "        resolve();" ++
                "      }" ++
                "    }, 1);" ++
                "  });" ++
                "  return coercedDelay >= 10 && firedWithPatchedDate === true && repeatedIntervalCalls === 3;" ++
                "})()",
            );

            const ok6 = ok5 && client.evalTrue(
                "(async () => {" ++
                "  const order = [];" ++
                "  await new Promise((resolve) => {" ++
                "    setTimeout(() => { order.push(1); }, 0);" ++
                "    setTimeout(() => { order.push(2); }, 0);" ++
                "    setTimeout(() => { order.push(3); }, 0);" ++
                "    setTimeout(resolve, 0);" ++
                "  });" ++
                "  return order.length === 3 && order[0] === 1 && order[1] === 2 && order[2] === 3;" ++
                "})()",
            );

            const ok7 = ok6 && client.evalTrue(
                "(async () => {" ++
                "  const order = [];" ++
                "  await new Promise((resolve) => {" ++
                "    setTimeout(() => {" ++
                "      order.push('timer-a');" ++
                "      Promise.resolve()" ++
                "        .then(() => { order.push('microtask-a'); })" ++
                "        .then(() => {" ++
                "          order.push('microtask-b');" ++
                "          clearTimeout(timerB);" ++
                "        });" ++
                "    }, 0);" ++
                "    const timerB = setTimeout(() => { order.push('timer-b'); }, 0);" ++
                "    setTimeout(resolve, 10);" ++
                "  });" ++
                "  return order.length === 3 && order[0] === 'timer-a' && order[1] === 'microtask-a' && order[2] === 'microtask-b';" ++
                "})()",
            );

            const ok8 = ok7 && client.evalTrue(
                "(async () => {" ++
                "  const originalRaf = requestAnimationFrame;" ++
                "  requestAnimationFrame = (callback) => originalRaf(callback);" ++
                "  const res = await new Promise((resolve) => {" ++
                "    const timeout = setTimeout(() => resolve('timeout'), 1000);" ++
                "    requestAnimationFrame(() => {" ++
                "      clearTimeout(timeout);" ++
                "      resolve('raf');" ++
                "    });" ++
                "  });" ++
                "  return res === 'raf';" ++
                "})()",
            );

            const ok9 = ok8 && client.evalTrue(
                "(async () => {" ++
                "  let ranAfterThrow = false;" ++
                "  await new Promise((resolve) => {" ++
                "    setTimeout(() => { throw new Error('expected timer-wheel test error'); }, 0);" ++
                "    setTimeout(() => {" ++
                "      ranAfterThrow = true;" ++
                "      resolve();" ++
                "    }, 0);" ++
                "  });" ++
                "  return ranAfterThrow === true;" ++
                "})()",
            );

            ok = ok9;
        }
        checkCase(
            "e2e_timer_wheel",
            *passed,
            *failed,
            "page timers share one native wake without losing timer semantics",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an awaited evaluation sleeps until the next page timer")) {
        let ok = client.resetTarget() && client.setContent("");
        if (ok) {
            const before = getWakesFired(alloc, *client);
            if (before != null) {
                const tick_res = client.evaluate(
                    "new Promise((resolve) => {" ++
                    "  let left = 10;" ++
                    "  (function tick() { if (--left === 0) resolve(true); else setTimeout(tick, 20); })();" ++
                    "})",
                ) catch "";
                const eval_ok = tick_res.len > 0 && std.mem.indexOf(u8, tick_res, "\"value\":true") != null;
                if (tick_res.len > 0) alloc.free(tick_res);
                const after = getWakesFired(alloc, *client);
                if (after != null && eval_ok) {
                    const fired = after.? - before.?;
                    ok = fired <= 60;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_timer_wheel",
            *passed,
            *failed,
            "an awaited evaluation sleeps until the next page timer",
            ok,
        );
    }

    std.debug.print("[e2e_timer_wheel] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
