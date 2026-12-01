import { CdpClient, checkCase, shouldRunCase } from "./batch21_helpers";

const CHAIN =
    "new Promise(resolve => {" ++
    "  let n = 0;" ++
    "  const channel = new MessageChannel();" ++
    "  channel.port1.onmessage = () => {" ++
    "    if (++n < 8) channel.port2.postMessage(0);" ++
    "    else resolve(n);" ++
    "  };" ++
    "  channel.port2.postMessage(0);" ++
    "})";

const TIMER_ORDER =
    "new Promise(resolve => {" ++
    "  const order = [];" ++
    "  setTimeout(() => {" ++
    "    order.push('timer-a');" ++
    "    Promise.resolve().then(() => order.push('microtask-a'));" ++
    "  }, 0);" ++
    "  setTimeout(() => {" ++
    "    order.push('timer-b');" ++
    "    resolve(order);" ++
    "  }, 0);" ++
    "})";

const NATIVE_MICROTASK_ORDER =
    "new Promise(resolve => {" ++
    "  const order = [];" ++
    "  setTimeout(() => order.push('timer'), 0);" ++
    "  queueMicrotask(() => order.push('microtask'));" ++
    "  setTimeout(() => resolve(order), 0);" ++
    "})";

const MUTATION_OBSERVER_ORDER =
    "new Promise(resolve => {" ++
    "  const order = [];" ++
    "  const observer = new MutationObserver(() => order.push('observer'));" ++
    "  observer.observe(document.body, { attributes: true });" ++
    "  setTimeout(() => order.push('timer'), 0);" ++
    "  document.body.setAttribute('data-order', '1');" ++
    "  setTimeout(() => {" ++
    "    observer.disconnect();" ++
    "    resolve(order);" ++
    "  }, 0);" ++
    "})";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_awaited_eval_message_channel] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "awaited evaluate drains message-channel timers")) {
        const set_ok = client.setContent("<main>awaited eval</main>");
        const ok = set_ok && client.evalContains(CHAIN, "\"value\":8");
        checkCase(
            "e2e_awaited_eval_message_channel",
            *passed,
            *failed,
            "awaited evaluate drains message-channel timers",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "awaited evaluation checkpoints microtasks between page timers")) {
        const set_ok = client.setContent("<main>timer ordering</main>");
        const ok = set_ok && client.evalContains(
            TIMER_ORDER,
            "\"value\":[\"timer-a\",\"microtask-a\",\"timer-b\"]",
        );
        checkCase(
            "e2e_awaited_eval_message_channel",
            *passed,
            *failed,
            "awaited evaluation checkpoints microtasks between page timers",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "awaited evaluation runs native microtasks before overdue timers")) {
        const set_ok = client.setContent("<main>native ordering</main>");
        const ok1 = set_ok && client.evalContains(
            NATIVE_MICROTASK_ORDER,
            "\"value\":[\"microtask\",\"timer\"]",
        );
        const ok2 = set_ok && client.evalContains(
            MUTATION_OBSERVER_ORDER,
            "\"value\":[\"observer\",\"timer\"]",
        );
        checkCase(
            "e2e_awaited_eval_message_channel",
            *passed,
            *failed,
            "awaited evaluation runs native microtasks before overdue timers",
            ok1 && ok2,
        );
    }

    std.debug.print("[e2e_awaited_eval_message_channel] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
