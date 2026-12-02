import { CdpClient, checkCase, shouldRunCase } from "./batch50_helpers";

const CHROME_LINUX_UA =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/151.0.7000.12 Safari/537.36";

const READ_UA_DATA_JS =
    "(async () => {" ++
    "  const data = Reflect.get(navigator, 'userAgentData');" ++
    "  if (typeof data !== 'object' || data === null) return null;" ++
    "  const getHigh = Reflect.get(data, 'getHighEntropyValues');" ++
    "  const high = typeof getHigh === 'function'" ++
    "    ? await Reflect.apply(getHigh, data, [['uaFullVersion', 'architecture']])" ++
    "    : null;" ++
    "  return {" ++
    "    brands: Reflect.get(data, 'brands')," ++
    "    mobile: Reflect.get(data, 'mobile')," ++
    "    platform: Reflect.get(data, 'platform')," ++
    "    high," ++
    "  };" ++
    "})()";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigator_user_agent_data] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the engine's own default UA has no userAgentData")) {
        const set_ok = client.setContent("<p>ua</p>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  if (navigator.userAgent.indexOf('CapSurf/') === -1) return false;" ++
            "  const got = await " ++ READ_UA_DATA_JS ++ ";" ++
            "  return got === null;" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_user_agent_data",
            *passed,
            *failed,
            "the engine's own default UA has no userAgentData",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a Chrome UA override gets matching userAgentData")) {
        const ua_ok = client.setUserAgent(CHROME_LINUX_UA);
        const set_ok = client.setContent("<p>ua</p>");
        const ok = ua_ok && set_ok && client.evalTrue(
            "(async () => {" ++
            "  if (navigator.userAgent !== '" ++ CHROME_LINUX_UA ++ "') return false;" ++
            "  const got = await " ++ READ_UA_DATA_JS ++ ";" ++
            "  if (!got || got.mobile !== false || got.platform !== 'Linux') return false;" ++
            "  const hasBrand = Array.isArray(got.brands) && got.brands.some((b) => b && b.brand === 'Chromium' && b.version === '151');" ++
            "  if (!hasBrand) return false;" ++
            "  if (!got.high || got.high.uaFullVersion !== '151.0.7000.12' || got.high.architecture !== 'x86') return false;" ++
            "  return true;" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_user_agent_data",
            *passed,
            *failed,
            "a Chrome UA override gets matching userAgentData",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a non-Chromium UA has no userAgentData")) {
        const ua_ok = client.setUserAgent("Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0");
        const set_ok = client.setContent("<p>ua</p>");
        const ok = ua_ok && set_ok && client.evalTrue(
            "(() => {" ++
            "  return navigator.userAgent.includes('Firefox/140.0') && !('userAgentData' in navigator);" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_user_agent_data",
            *passed,
            *failed,
            "a non-Chromium UA has no userAgentData",
            ok,
        );
    }

    std.debug.print("[e2e_navigator_user_agent_data] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
