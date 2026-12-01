import { CdpClient, checkCase, extractJsonInt, shouldRunCase, sleepMs } from "./batch29_helpers";

const TREE_COUNT: i64 = 40;
const PRESSURE_ROUNDS: usize = 200;
const SETTLE_MS: u64 = 100;
const SWEEP_SETTLE_MS: u64 = 1500;
const NODE_SLACK: i64 = 10;

const PAGE =
    "<main></main><script>" ++
    "  const host = document.querySelector(\"main\");" ++
    "  globalThis.churnOwnedCache = (kind) => {" ++
    "    for (let i = 0; i < 40; i++) {" ++
    "      const root = document.createElement(\"section\");" ++
    "      const child = document.createElement(kind === \"sheet\" ? \"style\" : kind === \"track\" ? \"track\" : \"i\");" ++
    "      root.appendChild(child);" ++
    "      host.appendChild(root);" ++
    "      if (kind === \"sheet\") {" ++
    "        child.textContent = \".test { color: red; }\";" ++
    "        void child.sheet.cssRules.length;" ++
    "      } else if (kind === \"track\") {" ++
    "        child.track.mode = \"showing\";" ++
    "      } else {" ++
    "        child.setAttribute(\"data-token\", \"kept\");" ++
    "        void child.getAttributeNode(\"data-token\");" ++
    "      }" ++
    "      root.remove();" ++
    "    }" ++
    "  };" ++
    "  globalThis.pressureKeep = [];" ++
    "  globalThis.pressureOwnedCache = () => {" ++
    "    const a = [];" ++
    "    for (let i = 0; i < 300000; i++) a.push({ x: i, y: [i] });" ++
    "    pressureKeep.push(a);" ++
    "    if (pressureKeep.length > 3) pressureKeep.shift();" ++
    "  };" ++
    "  globalThis.setupConnectedCaches = () => {" ++
    "    const main = document.querySelector(\"main\");" ++
    "    main.setAttribute(\"data-state\", \"before\");" ++
    "    main.getAttributeNode(\"data-state\").marker = \"kept\";" ++
    "    const style = document.createElement(\"style\");" ++
    "    style.textContent = \".test { color: red; }\";" ++
    "    const track = document.createElement(\"track\");" ++
    "    main.append(style, track);" ++
    "    style.sheet.disabled = true;" ++
    "    track.track.mode = \"showing\";" ++
    "  };" ++
    "</script>";

fn getNodeCount(client: *CdpClient): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "domNodes");
}

fn applyPressure(client: *CdpClient) {
    sleepMs(SETTLE_MS);
    const res = client.evaluate("globalThis.pressureOwnedCache()") catch return;
    client.alloc.free(res);
}

fn runDroppedKind(client: *CdpClient, kind: []const u8): bool {
    if (!client.setContent(PAGE)) return false;
    const before = getNodeCount(client) orelse return false;

    let expr_buf: [128]u8 = undefined;
    const expr = std.fmt.bufPrint(&expr_buf, "globalThis.churnOwnedCache('{s}')", .{kind}) catch return false;
    const churn_res = client.evaluate(expr) catch return false;
    client.alloc.free(churn_res);

    let remaining = getNodeCount(client) orelse return false;
    if (remaining <= before + TREE_COUNT) return false;

    let round: usize = 0;
    while (round < PRESSURE_ROUNDS && remaining > before + NODE_SLACK) : (round += 1) {
        applyPressure(client);
        remaining = getNodeCount(client) orelse return false;
    }
    return remaining <= before + NODE_SLACK;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_detached_owned_caches] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "dropped attr objects do not root their detached trees")) {
        const ok = runDroppedKind(*client, "attr");
        checkCase(
            "e2e_detached_owned_caches",
            *passed,
            *failed,
            "dropped attr objects do not root their detached trees",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "dropped sheet objects do not root their detached trees")) {
        const ok = runDroppedKind(*client, "sheet");
        checkCase(
            "e2e_detached_owned_caches",
            *passed,
            *failed,
            "dropped sheet objects do not root their detached trees",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "dropped track objects do not root their detached trees")) {
        const ok = runDroppedKind(*client, "track");
        checkCase(
            "e2e_detached_owned_caches",
            *passed,
            *failed,
            "dropped track objects do not root their detached trees",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "held node-owned objects preserve identity, state, and owner after a sweep")) {
        let ok = client.setContent(
            "<main></main><script>" ++
            "  const root = document.createElement('section');" ++
            "  const owner = document.createElement('i');" ++
            "  owner.setAttribute('data-token', 'before');" ++
            "  const style = document.createElement('style');" ++
            "  style.textContent = '.test { color: red; }';" ++
            "  const track = document.createElement('track');" ++
            "  root.append(owner, style, track);" ++
            "  document.querySelector('main').appendChild(root);" ++
            "  globalThis.heldObjects = {" ++
            "    attr: owner.getAttributeNode('data-token')," ++
            "    sheet: style.sheet," ++
            "    track: track.track," ++
            "  };" ++
            "  heldObjects.track.mode = 'showing';" ++
            "  root.remove();" ++
            "</script>",
        );

        if (ok) {
            sleepMs(SWEEP_SETTLE_MS);
            ok = client.evalTrue(
                "(() => {" ++
                "  const held = globalThis.heldObjects;" ++
                "  if (typeof held !== 'object' || held === null) return false;" ++
                "  const attr = held.attr;" ++
                "  const sheet = held.sheet;" ++
                "  const track = held.track;" ++
                "  if (!(attr instanceof Attr) || !(sheet instanceof CSSStyleSheet) || typeof track !== 'object' || track === null) return false;" ++
                "  const owner = attr.ownerElement;" ++
                "  const style = sheet.ownerNode;" ++
                "  if (!owner || !(style instanceof HTMLStyleElement)) return false;" ++
                "  const root = owner.parentElement;" ++
                "  if (!root) return false;" ++
                "  const trackOwner = root.querySelector('track');" ++
                "  if (!trackOwner) return false;" ++
                "  attr.value = 'after';" ++
                "  document.body.appendChild(root);" ++
                "  return owner.getAttributeNode('data-token') === attr" ++
                "    && owner.getAttribute('data-token') === 'after'" ++
                "    && style.sheet === sheet" ++
                "    && sheet.cssRules[0]?.cssText === '.test { color: red; }'" ++
                "    && trackOwner.track === track" ++
                "    && track.mode === 'showing'" ++
                "    && root.isConnected === true;" ++
                "})()",
            );
        }

        checkCase(
            "e2e_detached_owned_caches",
            *passed,
            *failed,
            "held node-owned objects preserve identity, state, and owner after a sweep",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "connected owners preserve cache state even when the values are not held")) {
        let ok = client.setContent(PAGE);
        if (ok) {
            const setup_res = client.evaluate("globalThis.setupConnectedCaches()") catch "";
            if (setup_res.len > 0) alloc.free(setup_res);

            let round: usize = 0;
            while (round < PRESSURE_ROUNDS) : (round += 1) {
                applyPressure(*client);
            }

            ok = client.evalTrue(
                "(() => {" ++
                "  const main = document.querySelector('main');" ++
                "  const attr = main?.getAttributeNode('data-state');" ++
                "  const sheet = main?.querySelector('style')?.sheet;" ++
                "  const track = main?.querySelector('track')?.track;" ++
                "  if (!attr || !sheet || !track) return false;" ++
                "  return attr.marker === 'kept' && sheet.disabled === true && track.mode === 'showing';" ++
                "})()",
            );
        }

        checkCase(
            "e2e_detached_owned_caches",
            *passed,
            *failed,
            "connected owners preserve cache state even when the values are not held",
            ok,
        );
    }

    std.debug.print("[e2e_detached_owned_caches] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
