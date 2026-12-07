// test/e2e/cp/test_direct_cdp_e2e_batch47.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 47 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. static-node-list-item (test/e2e/static-node-list-item.e2e.test.ts)
//   2. document-created-legacy-members (test/e2e/document-created-legacy-members.e2e.test.ts)
//   3. evaluate-native-throw (test/e2e/evaluate-native-throw.e2e.test.ts)
//   4. alert-non-throwing (test/e2e/alert-non-throwing.e2e.test.ts)
//   5. no-set-immediate (test/e2e/no-set-immediate.e2e.test.ts)
//   6. computed-custom-property (test/e2e/computed-custom-property.e2e.test.ts)
//   7. collection-named-shadowing (test/e2e/collection-named-shadowing.e2e.test.ts)
//   8. computed-style-cache (test/e2e/computed-style-cache.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

// ---------------------------------------------------------------------------
// 1. static-node-list-item (test/e2e/static-node-list-item.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runStaticNodeListItem(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.body.innerHTML = '<p id=a></p><p id=b></p>';\n" ++
            "  const list = document.querySelectorAll('p');\n" ++
            "  const actual = {\n" ++
            "    first: list.item(0) === list[0] && list[0].id,\n" ++
            "    second: list.item(1) === list[1] && list[1].id,\n" ++
            "    past: list.item(2),\n" ++
            "    empty: document.querySelectorAll('::before').item(0),\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify({\n" ++
            "    first: 'a',\n" ++
            "    second: 'b',\n" ++
            "    past: null,\n" ++
            "    empty: null,\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "static-node-list-item", ok);
}

// ---------------------------------------------------------------------------
// 2. document-created-legacy-members (test/e2e/document-created-legacy-members.e2e.test.ts)
// ---------------------------------------------------------------------------

const CREATED_LEGACY_HTML =
    "<!doctype html><script>\n" ++
    "  (function () {\n" ++
    "    var doc = document.implementation.createHTMLDocument('t');\n" ++
    "    doc.body.setAttribute('link', 'red');\n" ++
    "    doc.bgColor = 'blue';\n" ++
    "    globalThis.__createdReport = JSON.stringify({\n" ++
    "      colors: [doc.linkColor, doc.body.getAttribute('bgcolor'), doc.fgColor],\n" ++
    "      lastModified: /^\\d\\d\\/\\d\\d\\/\\d\\d\\d\\d \\d\\d:\\d\\d:\\d\\d$/.test(doc.lastModified),\n" ++
    "    });\n" ++
    "  })();\n" ++
    "</script>";

fn runDocumentCreatedLegacyMembers(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CREATED_LEGACY_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(globalThis.__createdReport || '{}');\n" ++
            "  return JSON.stringify(r) === JSON.stringify({\n" ++
            "    colors: ['red', 'blue', ''],\n" ++
            "    lastModified: true,\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "document-created-legacy-members", ok);
}

// ---------------------------------------------------------------------------
// 3. evaluate-native-throw (test/e2e/evaluate-native-throw.e2e.test.ts)
// ---------------------------------------------------------------------------

fn checkNativeThrowExpr(client: *DirectCdpClient, expr: []const u8): bool {
    const raw = client.eval(expr) catch return false;
    defer client.alloc.free(raw);
    if (std.mem.indexOf(u8, raw, "\"exceptionDetails\"") == null) return false;
    if (std.mem.indexOf(u8, raw, "\"TypeError\"") == null) return false;
    if (std.mem.indexOf(u8, raw, "TypeError: broken styles") == null) return false;
    return true;
}

fn runEvaluateNativeThrow(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<script>window.fail = () => { throw new TypeError(\"broken styles\"); };</script>");
    }
    if (ok) {
        ok = checkNativeThrowExpr(client, "fail()") &&
            checkNativeThrowExpr(client, "[1].map(() => fail())") &&
            checkNativeThrowExpr(client, "(async () => fail())()");
    }
    recordCase(res, "evaluate-native-throw", ok);
}

// ---------------------------------------------------------------------------
// 4. alert-non-throwing (test/e2e/alert-non-throwing.e2e.test.ts)
// ---------------------------------------------------------------------------

const ALERT_NON_THROWING_HTML =
    "<!doctype html><script>\n" ++
    "  (function () {\n" ++
    "    var out = { type: typeof window.alert, threw: null, returned: null };\n" ++
    "    try {\n" ++
    "      out.returned = String(alert('kitesurf alert probe'));\n" ++
    "    } catch (e) {\n" ++
    "      out.threw = String((e && e.message) || e);\n" ++
    "    }\n" ++
    "    globalThis.__alertReport = JSON.stringify(out);\n" ++
    "  })();\n" ++
    "</script>";

fn runAlertNonThrowing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(ALERT_NON_THROWING_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(globalThis.__alertReport || '{}');\n" ++
            "  return JSON.stringify(r) === JSON.stringify({\n" ++
            "    type: 'function',\n" ++
            "    threw: null,\n" ++
            "    returned: 'undefined',\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "alert-non-throwing", ok);
}

// ---------------------------------------------------------------------------
// 5. no-set-immediate (test/e2e/no-set-immediate.e2e.test.ts)
// ---------------------------------------------------------------------------

const NO_SET_IMMEDIATE_HTML =
    "<!doctype html><script>globalThis.__seen = [typeof setImmediate, typeof clearImmediate, 'setImmediate' in globalThis].join();</script>";

fn runNoSetImmediate(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(NO_SET_IMMEDIATE_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const out = {\n" ++
            "    script: globalThis.__seen,\n" ++
            "    evaluate: [typeof setImmediate, typeof clearImmediate].join(),\n" ++
            "  };\n" ++
            "  return out.script === 'undefined,undefined,false' && out.evaluate === 'undefined,undefined';\n" ++
            "})()",
        );
    }
    recordCase(res, "no-set-immediate", ok);
}

// ---------------------------------------------------------------------------
// 6. computed-custom-property (test/e2e/computed-custom-property.e2e.test.ts)
// ---------------------------------------------------------------------------

const COMPUTED_CUSTOM_PROP_HTML =
    "<!doctype html><style>\n" ++
    "  #outer { --font-size: 17px; --gap: 4px; }\n" ++
    "  #inner { --scaled: calc(var(--gap) * 2); --own:  hello  world ; }\n" ++
    "</style><div id=outer><span id=inner>x</span></div>";

fn runComputedCustomProperty(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(COMPUTED_CUSTOM_PROP_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const byId = (id) => {\n" ++
            "    const el = document.getElementById(id);\n" ++
            "    if (!el) throw new Error('no #' + id);\n" ++
            "    return el;\n" ++
            "  };\n" ++
            "  const cs = getComputedStyle(byId('inner'));\n" ++
            "  const bulkFirst = getComputedStyle(byId('outer'));\n" ++
            "  void bulkFirst.cssText;\n" ++
            "  const read = {\n" ++
            "    inherited: cs.getPropertyValue('--font-size'),\n" ++
            "    own: cs.getPropertyValue('--own'),\n" ++
            "    substituted: cs.getPropertyValue('--scaled'),\n" ++
            "    unset: cs.getPropertyValue('--nope'),\n" ++
            "    afterBulk: bulkFirst.getPropertyValue('--gap'),\n" ++
            "    parsed: parseInt(cs.getPropertyValue('--font-size')),\n" ++
            "  };\n" ++
            "  return JSON.stringify(read) === JSON.stringify({\n" ++
            "    inherited: '17px',\n" ++
            "    own: 'hello  world',\n" ++
            "    substituted: 'calc(4px * 2)',\n" ++
            "    unset: '',\n" ++
            "    afterBulk: '4px',\n" ++
            "    parsed: 17,\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "computed-custom-property", ok);
}

// ---------------------------------------------------------------------------
// 7. collection-named-shadowing (test/e2e/collection-named-shadowing.e2e.test.ts)
// ---------------------------------------------------------------------------

const COLLECTION_SHADOW_HTML =
    "<!doctype html><select id=\"s\"><option id=\"add\">a</option><option id=\"selectedIndex\" selected>b</option>\n" ++
    "<option id=\"plain\">c</option></select>\n" ++
    "<script>\n" ++
    "  (function () {\n" ++
    "    var options = document.getElementById('s').options;\n" ++
    "    globalThis.__shadowReport = JSON.stringify({\n" ++
    "      members: [typeof options.add, typeof options.remove, options.selectedIndex],\n" ++
    "      named: [options.plain === document.getElementById('plain'),\n" ++
    "        options.namedItem('add') === document.getElementById('add')],\n" ++
    "      reflection: [Object.getOwnPropertyDescriptor(options, 'add'),\n" ++
    "        Object.getOwnPropertyNames(options).filter(function (k) { return isNaN(k); }),\n" ++
    "        Object.getOwnPropertyDescriptor(options, 'plain').value === document.getElementById('plain'),\n" ++
    "        delete options.add, typeof options.add, delete options.plain],\n" ++
    "    });\n" ++
    "  })();\n" ++
    "</script>";

fn runCollectionNamedShadowing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(COLLECTION_SHADOW_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(globalThis.__shadowReport || '{}');\n" ++
            "  return JSON.stringify(r) === JSON.stringify({\n" ++
            "    members: ['function', 'function', 1],\n" ++
            "    named: [true, true],\n" ++
            "    reflection: [null, ['plain'], true, true, 'function', false],\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "collection-named-shadowing", ok);
}

// ---------------------------------------------------------------------------
// 8. computed-style-cache (test/e2e/computed-style-cache.e2e.test.ts)
// ---------------------------------------------------------------------------

const COMPUTED_STYLE_CACHE_HTML =
    "<!doctype html><style>\n" ++
    "  #t { width: 10px; color: rgb(1, 2, 3); }\n" ++
    "  #t::before { content: 'x'; width: 90px; color: rgb(9, 9, 9); }\n" ++
    "  #t.go { width: 70px; }\n" ++
    "</style>\n" ++
    "<div id=\"t\">x</div>";

fn runComputedStyleCache(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(COMPUTED_STYLE_CACHE_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  if (!t) return false;\n" ++
            "  const before = getComputedStyle(t).width;\n" ++
            "  t.style.width = '50px';\n" ++
            "  const afterInline = getComputedStyle(t).width;\n" ++
            "  t.style.width = '60px';\n" ++
            "  const afterSecond = getComputedStyle(t).width;\n" ++
            "  const colorAfterWrites = getComputedStyle(t).color;\n" ++
            "  t.style.width = '';\n" ++
            "  const elemWidth = getComputedStyle(t).width;\n" ++
            "  const pseudoWidth = getComputedStyle(t, '::before').width;\n" ++
            "  const elemWidthAgain = getComputedStyle(t).width;\n" ++
            "  const pseudoColor = getComputedStyle(t, '::before').color;\n" ++
            "  return before === '10px' &&\n" ++
            "    afterInline === '50px' &&\n" ++
            "    afterSecond === '60px' &&\n" ++
            "    colorAfterWrites === 'rgb(1, 2, 3)' &&\n" ++
            "    elemWidth === '10px' &&\n" ++
            "    pseudoWidth === '90px' &&\n" ++
            "    elemWidthAgain === '10px' &&\n" ++
            "    pseudoColor === 'rgb(9, 9, 9)';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  if (!t) return false;\n" ++
            "  const seed = getComputedStyle(t).width;\n" ++
            "  t.classList.add('go');\n" ++
            "  await new Promise((resolve) => setTimeout(resolve, 0));\n" ++
            "  return seed === '10px' && getComputedStyle(t).width === '70px';\n" ++
            "})()",
        );
    }
    recordCase(res, "computed-style-cache", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runStaticNodeListItem(&client, res);
    runDocumentCreatedLegacyMembers(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runEvaluateNativeThrow(&client, res);
    runAlertNonThrowing(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNoSetImmediate(&client, res);
    runComputedCustomProperty(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCollectionNamedShadowing(&client, res);
    runComputedStyleCache(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 47 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
