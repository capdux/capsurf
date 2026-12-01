import { CdpClient, checkCase, extractJsonInt, shouldRunCase, sleepMs } from "./batch29_helpers";

struct MemStats {
    dom_nodes: i64 = 0,
    demoted: i64 = 0,
    revived: i64 = 0,
    reclaimed: i64 = 0,
}

const PAGE =
    "<div id=feed></div><script>" ++
    "  const feed = document.getElementById(\"feed\");" ++
    "  globalThis.__churn = (rows) => {" ++
    "    for (let i = 0; i < rows; i++) {" ++
    "      const row = document.createElement(\"article\");" ++
    "      for (let j = 0; j < 10; j++) {" ++
    "        const s = document.createElement(\"span\");" ++
    "        s.textContent = \"post \" + i + \".\" + j;" ++
    "        s.__fiber = { i, j };" ++
    "        row.appendChild(s);" ++
    "      }" ++
    "      feed.appendChild(row);" ++
    "      if (feed.childNodes.length > 5) feed.removeChild(feed.firstChild);" ++
    "    }" ++
    "    return feed.childNodes.length;" ++
    "  };" ++
    "  globalThis.__keep = [];" ++
    "  globalThis.__pressure = () => {" ++
    "    const a = [];" ++
    "    for (let i = 0; i < 300000; i++) a.push({ x: i, y: [i] });" ++
    "    __keep.push(a);" ++
    "    if (__keep.length > 3) __keep.shift();" ++
    "    return a.length;" ++
    "  };" ++
    "</script>";

fn getStats(client: *CdpClient): MemStats? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);

    const dom_nodes = extractJsonInt(res, "domNodes") orelse return null;
    const demoted = extractJsonInt(res, "demoted") orelse return null;
    const revived = extractJsonInt(res, "revived") orelse return null;
    const reclaimed = extractJsonInt(res, "reclaimed") orelse return null;

    return MemStats{
        dom_nodes: dom_nodes,
        demoted: demoted,
        revived: revived,
        reclaimed: reclaimed,
    };
}

fn runPressure(client: *CdpClient) {
    const res = client.evaluate("globalThis.__pressure()") catch return;
    client.alloc.free(res);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_detached_node_reclaim] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "removed subtrees nothing references are freed")) {
        let ok = client.setContent(PAGE);
        if (ok) {
            if (before_s := getStats(*client)) {
                const before = before_s.dom_nodes;
                const churn_res = client.evaluate("globalThis.__churn(500)") catch "";
                if (churn_res.len > 0) alloc.free(churn_res);

                if (mid_s := getStats(*client)) {
                    ok = (mid_s.dom_nodes - before) > 10000;
                    if (ok) {
                        let cur = mid_s;
                        let round: usize = 0;
                        while (round < 250 && (cur.dom_nodes - before) >= 2000) : (round += 1) {
                            sleepMs(100);
                            runPressure(*client);
                            if (next_s := getStats(*client)) {
                                cur = next_s;
                            } else {
                                ok = false;
                                break;
                            }
                        }
                        ok = ok && (cur.dom_nodes - before) < 2000;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "removed subtrees nothing references are freed",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a held detached node keeps its identity and expandos through a sweep")) {
        let ok = client.setContent(PAGE) && client.evalTrue(
            "(() => {" ++
            "  const feed = document.getElementById('feed');" ++
            "  const kept = document.createElement('section');" ++
            "  kept.__fiber = 'root';" ++
            "  kept.innerHTML = '<b>child</b>';" ++
            "  const child = kept.firstChild;" ++
            "  if (!child) return false;" ++
            "  child.__fiber = 'child';" ++
            "  feed.appendChild(kept);" ++
            "  feed.removeChild(kept);" ++
            "  globalThis.__child = kept.firstChild;" ++
            "  return true;" ++
            "})()",
        );

        if (ok) {
            if (cur_opt := getStats(*client)) {
                let cur = cur_opt;
                let round: usize = 0;
                while (round < 250 && cur.demoted <= 0) : (round += 1) {
                    sleepMs(100);
                    runPressure(*client);
                    if (next_s := getStats(*client)) {
                        cur = next_s;
                    } else {
                        ok = false;
                        break;
                    }
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            let p: usize = 0;
            while (p < 10) : (p += 1) {
                runPressure(*client);
            }
            ok = client.evalTrue(
                "(() => {" ++
                "  document.getElementById('feed').appendChild(globalThis.__child.parentNode);" ++
                "  globalThis.__child = undefined;" ++
                "  return true;" ++
                "})()",
            );
        }

        if (ok) {
            let p: usize = 0;
            while (p < 30) : (p += 1) {
                sleepMs(50);
                runPressure(*client);
            }
            ok = client.evalTrue(
                "(() => {" ++
                "  const root = document.getElementById('feed').lastChild;" ++
                "  const child = root ? root.firstChild : null;" ++
                "  return !!root && !!child && root.__fiber === 'root' && child.__fiber === 'child';" ++
                "})()",
            );
            if (ok) {
                if (after_s := getStats(*client)) {
                    ok = after_s.revived >= 2;
                } else {
                    ok = false;
                }
            }
        }

        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "a held detached node keeps its identity and expandos through a sweep",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a connected node keeps its expandos after the page drops its wrapper")) {
        let ok = client.setContent(PAGE) && client.evalTrue(
            "(() => {" ++
            "  const feed = document.getElementById('feed');" ++
            "  const el = document.createElement('div');" ++
            "  el.__fiber = 'connected';" ++
            "  feed.appendChild(el);" ++
            "  const moved = document.createElement('p');" ++
            "  moved.__fiber = 'moved';" ++
            "  feed.appendChild(moved);" ++
            "  feed.removeChild(moved);" ++
            "  feed.appendChild(moved);" ++
            "  return true;" ++
            "})()",
        );

        if (ok) {
            let p: usize = 0;
            while (p < 30) : (p += 1) {
                sleepMs(50);
                runPressure(*client);
            }
            ok = client.evalTrue(
                "JSON.stringify([...document.getElementById('feed').children].map((c) => c.__fiber ?? null)) === '[\"connected\",\"moved\"]'",
            );
        }

        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "a connected node keeps its expandos after the page drops its wrapper",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an unreferenced new Image() still fires its load event")) {
        let ok = client.navigate("https://ks.invalid/__fixtures/xhr-boot.html");
        if (ok) {
            const setup_res = client.evaluate(
                "(() => {" ++
                "  globalThis.__loaded = 0;" ++
                "  globalThis.__keep = [];" ++
                "  globalThis.__pressure = () => {" ++
                "    const a = [];" ++
                "    for (let i = 0; i < 300000; i++) a.push({ x: i, y: [i] });" ++
                "    __keep.push(a);" ++
                "    if (__keep.length > 3) __keep.shift();" ++
                "    return a.length;" ++
                "  };" ++
                "  for (let i = 0; i < 5; i++) {" ++
                "    const img = new Image();" ++
                "    img.onload = () => { globalThis.__loaded++; };" ++
                "    img.src = '/__fixtures/slow-headers-red.png?ms=4000&i=' + i;" ++
                "  }" ++
                "  document.body.appendChild(document.createElement('i')).remove();" ++
                "  return 1;" ++
                "})()",
            ) catch "";
            if (setup_res.len > 0) alloc.free(setup_res);

            let loaded: i64 = 0;
            let round: usize = 0;
            while (round < 120 && loaded < 5) : (round += 1) {
                sleepMs(100);
                runPressure(*client);
                if (v := client.evalInt("globalThis.__loaded")) {
                    loaded = v;
                }
            }
            ok = loaded == 5;
        }

        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "an unreferenced new Image() still fires its load event",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a removed node with a listener that closes over it is freed")) {
        let ok = client.setContent(
            PAGE ++
            "<script>" ++
            "  globalThis.__listenerChurn = () => {" ++
            "    for (let i = 0; i < 300; i++) {" ++
            "      const row = document.createElement('div');" ++
            "      row.innerHTML = '<span>a</span><span>b</span>';" ++
            "      row.addEventListener('click', () => row.classList.toggle('on'));" ++
            "      feed.appendChild(row);" ++
            "      feed.removeChild(row);" ++
            "    }" ++
            "    return 1;" ++
            "  };" ++
            "</script>",
        );

        if (ok) {
            if (before_s := getStats(*client)) {
                const before = before_s.dom_nodes;
                const churn_res = client.evaluate("globalThis.__listenerChurn()") catch "";
                if (churn_res.len > 0) alloc.free(churn_res);

                if (cur_opt := getStats(*client)) {
                    let cur = cur_opt;
                    let round: usize = 0;
                    while (round < 250 && (cur.dom_nodes - before) >= 300) : (round += 1) {
                        sleepMs(100);
                        runPressure(*client);
                        if (next_s := getStats(*client)) {
                            cur = next_s;
                        } else {
                            ok = false;
                            break;
                        }
                    }
                    ok = ok && (cur.dom_nodes - before) < 300;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "a removed node with a listener that closes over it is freed",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "dropping a replaced ID owner keeps the bare global of its connected successor")) {
        const set_ok = client.setContent(
            "<div id=\"cloneHost\"><p id=\"remounted\">clone</p></div><div id=\"host\"><p id=\"app\">old</p></div><script>" ++
            "  const cloneHost = document.getElementById('cloneHost');" ++
            "  document.body.appendChild(cloneHost.cloneNode(true));" ++
            "  cloneHost.textContent = '';" ++
            "  const host = document.getElementById('host');" ++
            "  host.textContent = '';" ++
            "  const next = document.createElement('p');" ++
            "  next.id = 'app';" ++
            "  next.textContent = 'new';" ++
            "  host.appendChild(next);" ++
            "  globalThis.remountResult = [" ++
            "    typeof remounted === 'undefined' ? null : remounted.textContent," ++
            "    typeof app === 'undefined' ? null : app.textContent," ++
            "  ];" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "JSON.stringify(globalThis.remountResult) === '[\"clone\",\"new\"]'",
        );
        checkCase(
            "e2e_detached_node_reclaim",
            *passed,
            *failed,
            "dropping a replaced ID owner keeps the bare global of its connected successor",
            ok,
        );
    }

    std.debug.print("[e2e_detached_node_reclaim] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
