import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch29_helpers";

const SWEEP_SETTLE_MS: u64 = 1500;
const MOVE_ROUNDS: usize = 3;

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_detached_handler_identity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "holding a descendant preserves one inline and IDL handler across detach")) {
        let ok = client.setContent(
            "<main><button onclick=\"globalThis.inlineCalls++\"><span>held</span></button></main><script>" ++
            "globalThis.inlineCalls = 0;" ++
            "globalThis.idlCalls = 0;" ++
            "(() => {" ++
            "  const button = document.querySelector(\"button\");" ++
            "  button.oninput = () => globalThis.idlCalls++;" ++
            "  globalThis.heldLeaf = button.firstElementChild;" ++
            "  button.click();" ++
            "})();" ++
            "</script>",
        );

        if (ok) {
            let round: usize = 0;
            while (round < MOVE_ROUNDS) : (round += 1) {
                const detached = client.evalTrue(
                    "(() => {" ++
                    "  const leaf = globalThis.heldLeaf;" ++
                    "  if (!(leaf instanceof Element) || !leaf.parentElement) return false;" ++
                    "  leaf.parentElement.remove();" ++
                    "  return true;" ++
                    "})()",
                );
                if (!detached) {
                    ok = false;
                    break;
                }
                sleepMs(SWEEP_SETTLE_MS);
                const reattached = client.evalTrue(
                    "(() => {" ++
                    "  const leaf = globalThis.heldLeaf;" ++
                    "  if (!(leaf instanceof Element) || !(leaf.parentElement instanceof HTMLButtonElement)) return false;" ++
                    "  const button = leaf.parentElement;" ++
                    "  document.body.appendChild(button);" ++
                    "  button.click();" ++
                    "  button.dispatchEvent(new Event(\"input\"));" ++
                    "  return true;" ++
                    "})()",
                );
                if (!reattached) {
                    ok = false;
                    break;
                }
            }
        }

        if (ok) {
            ok = client.evalTrue(
                "globalThis.inlineCalls === 4 && globalThis.idlCalls === 3",
            );
        }

        checkCase(
            "e2e_detached_handler_identity",
            *passed,
            *failed,
            "holding a descendant preserves one inline and IDL handler across detach",
            ok,
        );
    }

    std.debug.print("[e2e_detached_handler_identity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
