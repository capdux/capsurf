// test/e2e/cp/test_direct_cdp_e2e_batch30.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 30 (4-thread concurrent, 32MB stack)
// Suites (8):
//   1. intrinsic-sizing (test/e2e/intrinsic-sizing.e2e.test.ts)
//   2. boa-long-comma-chain (test/e2e/boa-long-comma-chain.e2e.test.ts)
//   3. boa-contextual-class-name (test/e2e/boa-contextual-class-name.e2e.test.ts)
//   4. boa-typed-array-natives (test/e2e/boa-typed-array-natives.e2e.test.ts)
//   5. boa-deep-nesting (test/e2e/boa-deep-nesting.e2e.test.ts)
//   6. boa-accessor-descriptor (test/e2e/boa-accessor-descriptor.e2e.test.ts)
//   7. boa-error-stack (test/e2e/boa-error-stack.e2e.test.ts)
//   8. container-queries (test/e2e/container-queries.e2e.test.ts)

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

// 1. intrinsic-sizing (test/e2e/intrinsic-sizing.e2e.test.ts)
fn runIntrinsicSizing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // Case 1: a percentage-width block still contributes its content to a min-content width
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .row { display: flex; width: min-content; }" ++
            "  .fill { width: 100%; }" ++
            "  .fixed { width: 120px; height: 10px; }" ++
            "</style>" ++
            "<div class=\"row\"><div><div class=\"fill\"><div class=\"fixed\"></div></div></div></div>",
        );
        if (ok) {
            ok = client.evalTrue("document.querySelector('.row').getBoundingClientRect().width === 120");
        }
    }

    // Case 2: min-width on a text block reaches a shrink-to-fit inline-block
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .shrink { display: inline-block; }" ++
            "  .wide { min-width: 200px; }" ++
            "</style>" ++
            "<div class=\"shrink\"><div class=\"wide\">x</div></div>",
        );
        if (ok) {
            ok = client.evalTrue("document.querySelector('.shrink').getBoundingClientRect().width === 200");
        }
    }

    // Case 3: max-width on a text block bounds an absolutely positioned parent
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  body { width: 800px; }" ++
            "  .abs { position: absolute; top: 0; left: 0; }" ++
            "  .narrow { max-width: 200px; }" ++
            "</style>" ++
            "<div class=\"abs\"><div class=\"narrow\">antidisestablishmentarianism floccinaucinihilipilification</div></div>",
        );
        if (ok) {
            ok = client.evalTrue("document.querySelector('.abs').getBoundingClientRect().width === 200");
        }
    }

    // Case 4: an atomic inline sizes itself from its own width keyword
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  div { margin-bottom: 4px; }" ++
            "  span { display: inline-flex; flex-wrap: wrap; padding: 0 20px; }" ++
            "  i { display: block; width: 100px; height: 20px; }" ++
            "  #min { width: min-content; }" ++
            "  #max { width: max-content; }" ++
            "  #fill { width: stretch; }" ++
            "</style>" ++
            "<div><span id=\"min\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"max\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"fill\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"auto\"><i></i><i></i><i></i><i></i></span></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const size = (id) => { const r = document.getElementById(id).getBoundingClientRect(); return [r.width, r.height]; };" ++
                "  return JSON.stringify({ min: size('min'), max: size('max'), fill: size('fill'), auto: size('auto') }) === " ++
                "    JSON.stringify({ min: [140, 80], max: [440, 20], fill: [300, 40], auto: [300, 40] });" ++
                "})()",
            );
        }
    }

    recordCase(res, "intrinsic-sizing", ok);
}

// 2. boa-long-comma-chain (test/e2e/boa-long-comma-chain.e2e.test.ts)
fn runBoaLongCommaChain(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>t</title>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const n = 5000;" ++
            "  const chain = Array.from({ length: n }, (_, i) => 'f(' + i + ')').join(',');" ++
            "  const fn = new Function('const seen = []; const f = (v) => { seen.push(v); return v; }; const last = (' + chain + '); return [seen.length, seen.every((v, i) => v === i), last];');" ++
            "  const result = fn();" ++
            "  return JSON.stringify(result) === JSON.stringify([n, true, n - 1]);" ++
            "})()",
        );
    }
    recordCase(res, "boa-long-comma-chain", ok);
}

// 3. boa-contextual-class-name (test/e2e/boa-contextual-class-name.e2e.test.ts)
fn runBoaContextualClassName(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "var s = document.createElement('script');" ++
        "s.textContent = \"class of extends Array { tag() { return 'of'; } } var get = class get {}; window.parsed = new of().tag() + ':' + get.name + ':' + (class async {}).name;\";" ++
        "document.head.appendChild(s);" ++
        "setTimeout(function () { document.title = 'done ' + window.parsed; }, 100);" ++
        "</script>",
    );
    if (ok) {
        let matched = false;
        let i: u32 = 0;
        while (i < 200) : (i += 1) {
            if (client.evalTrue("document.title.startsWith('done')")) {
                matched = client.evalTrue("document.title === 'done of:get:async'");
                break;
            }
            * = usleep(10000);
        }
        ok = matched;
    }
    recordCase(res, "boa-contextual-class-name", ok);
}

// 4. boa-typed-array-natives (test/e2e/boa-typed-array-natives.e2e.test.ts)
fn runBoaTypedArrayNatives(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>t</title>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const bytes = new Uint8Array([0, 104, 105, 0]);" ++
            "  const decoder = new TextDecoder();" ++
            "  const decoded = [" ++
            "    decoder.decode(new Uint8Array([104, 105]))," ++
            "    decoder.decode(bytes.subarray(1, 3))," ++
            "    decoder.decode(new DataView(bytes.buffer, 1, 2))," ++
            "    decoder.decode(new Uint8Array([104, 105]).buffer)," ++
            "    decoder.decode(new Uint16Array([0x6968]))," ++
            "    decoder.decode(new TextEncoder().encode('v8'))" ++
            "  ];" ++
            "  return JSON.stringify(decoded) === JSON.stringify(['hi', 'hi', 'hi', 'hi', 'hi', 'v8']);" ++
            "})()",
        );
    }
    recordCase(res, "boa-typed-array-natives", ok);
}

// 5. boa-deep-nesting (test/e2e/boa-deep-nesting.e2e.test.ts)
fn runBoaDeepNesting(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>t</title>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const depth = 150;" ++
            "  let assignments = '7';" ++
            "  for (let i = 0; i < depth; i++) assignments = 'o.p' + i + '=(' + assignments + ')';" ++
            "  const chain = eval('(function () { var o = {}; ' + assignments + '; return [o.p0, o.p' + (depth - 1) + ', Object.keys(o).length]; })()');" ++
            "  if (JSON.stringify(chain) !== JSON.stringify([7, 7, depth])) return false;" ++
            "  let operators = '0';" ++
            "  for (let i = 0; i < depth; i++) operators = '(' + operators + ' * 1 + 1)';" ++
            "  if (eval(operators) !== depth) return false;" ++
            "  return [1, 2, 3].map((n) => n * 2).join() === '2,4,6';" ++
            "})()",
        );
    }
    recordCase(res, "boa-deep-nesting", ok);
}

// 6. boa-accessor-descriptor (test/e2e/boa-accessor-descriptor.e2e.test.ts)
fn runBoaAccessorDescriptor(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "var s = document.createElement('script');" ++
        "s.textContent = \"var calls = 0; window.boaProps = { plain: 1, get value() { calls++; return 'v'; }, set value(x) { window.boaSet = x; } };\";" ++
        "document.head.appendChild(s);" ++
        "setTimeout(function () {" ++
        "  var d = Object.getOwnPropertyDescriptor(window.boaProps, 'value');" ++
        "  d.set('typed');" ++
        "  document.title = JSON.stringify({" ++
        "    get: typeof d.get, set: typeof d.set, hasValue: 'value' in d, getterRan: window.calls," ++
        "    boaSet: window.boaSet, plain: Object.getOwnPropertyDescriptor(window.boaProps, 'plain').value" ++
        "  });" ++
        "}, 100);" ++
        "</script>",
    );
    if (ok) {
        let matched = false;
        let i: u32 = 0;
        while (i < 200) : (i += 1) {
            if (client.evalTrue("document.title.startsWith('{')")) {
                matched = client.evalTrue(
                    "JSON.stringify(JSON.parse(document.title)) === JSON.stringify({" ++
                    "  get: 'function', set: 'function', hasValue: false, getterRan: 0, boaSet: 'typed', plain: 1" ++
                    "})",
                );
                break;
            }
            * = usleep(10000);
        }
        ok = matched;
    }
    recordCase(res, "boa-accessor-descriptor", ok);
}

// 7. boa-error-stack (test/e2e/boa-error-stack.e2e.test.ts)
fn runBoaErrorStack(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "var s = document.createElement('script');" ++
        "s.textContent = \"var first = function (e) { return String(e.stack).split('\\\\n')[0]; }; var named = new Error('renamed'); named.name = 'ConfigError'; var out = [first(new TypeError('bad thing')), first(named), first(new Error())]; try { null.x; } catch (e) { out.push(String(e.stack).indexOf(e.message) >= 0); } window.__stacks = out;\";" ++
        "document.head.appendChild(s);" ++
        "</script>",
    );
    if (ok) {
        let matched = false;
        let i: u32 = 0;
        while (i < 200) : (i += 1) {
            if (client.evalTrue("!!globalThis.__stacks")) {
                matched = client.evalTrue(
                    "JSON.stringify(globalThis.__stacks) === JSON.stringify(['TypeError: bad thing', 'ConfigError: renamed', 'Error', true])",
                );
                break;
            }
            * = usleep(10000);
        }
        ok = matched;
    }
    recordCase(res, "boa-error-stack", ok);
}

// 8. container-queries (test/e2e/container-queries.e2e.test.ts)
fn runContainerQueries(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // Case 1: container shorthand and size queries use the laid-out container
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  .container { container: probe / inline-size; width: 800px; }" ++
            "  @container probe (width > 730px) {" ++
            "    .target { padding-left: 12rem; color: red; }" ++
            "  }" ++
            "</style>" ++
            "<div class=\"container\"><div class=\"target\">probe</div></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const container = document.querySelector('.container');" ++
                "  const target = document.querySelector('.target');" ++
                "  const containerStyle = getComputedStyle(container);" ++
                "  const targetStyle = getComputedStyle(target);" ++
                "  return JSON.stringify({" ++
                "    containerType: containerStyle.containerType," ++
                "    containerName: containerStyle.containerName," ++
                "    paddingLeft: targetStyle.paddingLeft," ++
                "    color: targetStyle.color" ++
                "  }) === JSON.stringify({" ++
                "    containerType: 'inline-size'," ++
                "    containerName: 'probe'," ++
                "    paddingLeft: '192px'," ++
                "    color: 'rgb(255, 0, 0)'" ++
                "  });" ++
                "})()",
            );
        }
    }

    // Case 2: a query inside a resized container sees the size the outer query gave it
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  .outer { container-type: inline-size; width: 800px; }" ++
            "  .inner { container-type: inline-size; width: 50%; }" ++
            "  @container (width > 700px) { .inner { width: 25%; } }" ++
            "  @container (width < 300px) { .leaf { padding-left: 7px; color: rgb(0, 128, 0); } }" ++
            "</style>" ++
            "<div class=\"outer\"><div class=\"inner\"><div class=\"leaf\">leaf</div></div></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const inner = document.querySelector('.inner');" ++
                "  const leafStyle = getComputedStyle(document.querySelector('.leaf'));" ++
                "  return JSON.stringify({" ++
                "    innerWidth: inner.getBoundingClientRect().width," ++
                "    paddingLeft: leafStyle.paddingLeft," ++
                "    color: leafStyle.color" ++
                "  }) === JSON.stringify({" ++
                "    innerWidth: 200," ++
                "    paddingLeft: '7px'," ++
                "    color: 'rgb(0, 128, 0)'" ++
                "  });" ++
                "})()",
            );
        }
    }

    recordCase(res, "container-queries", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIntrinsicSizing(&client, res);
    runBoaLongCommaChain(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaContextualClassName(&client, res);
    runBoaTypedArrayNatives(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaDeepNesting(&client, res);
    runBoaAccessorDescriptor(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaErrorStack(&client, res);
    runContainerQueries(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 30 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
