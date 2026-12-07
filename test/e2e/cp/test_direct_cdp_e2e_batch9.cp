// test/e2e/cp/test_direct_cdp_e2e_batch9.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 9 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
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

// 1. detached-handler-identity
fn runDetachedHandlerIdentity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<main><button onclick=\"globalThis.inlineCalls++\"><span>held</span></button></main><script>" ++
        "  globalThis.inlineCalls = 0;" ++
        "  globalThis.idlCalls = 0;" ++
        "  (() => {" ++
        "    const button = document.querySelector('button');" ++
        "    button.oninput = () => globalThis.idlCalls++;" ++
        "    globalThis.heldLeaf = button.firstElementChild;" ++
        "    button.click();" ++
        "  })();" ++
        "</script>",
    );
    let round: u32 = 0;
    while (ok && round < 3) : (round += 1) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const leaf = Reflect.get(globalThis, 'heldLeaf');" ++
            "  if (!(leaf instanceof Element) || !leaf.parentElement) return false;" ++
            "  leaf.parentElement.remove();" ++
            "  return true;" ++
            "})()",
        );
        if (ok) {
            ok = client.evalTrue("new Promise((resolve) => setTimeout(() => resolve(true), 1500))");
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const leaf = Reflect.get(globalThis, 'heldLeaf');" ++
                "  if (!(leaf instanceof Element) || !(leaf.parentElement instanceof HTMLButtonElement)) {" ++
                "    return false;" ++
                "  }" ++
                "  const button = leaf.parentElement;" ++
                "  document.body.appendChild(button);" ++
                "  button.click();" ++
                "  button.dispatchEvent(new Event('input'));" ++
                "  return true;" ++
                "})()",
            );
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "Reflect.get(globalThis, 'inlineCalls') === 4 && " ++
            "Reflect.get(globalThis, 'idlCalls') === 3",
        );
    }
    recordCase(res, "detached-handler-identity", ok);
}

// 2. dom-parser-dataset
fn runDomParserDataset(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate(
        "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3C%2Fbody%3E%3C%2Fhtml%3E",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const parsed = new DOMParser().parseFromString(" ++
            "    '<div data-post-count=\"7\" data-next-cursor=\"abc\"></div>'," ++
            "    'text/html'" ++
            "  );" ++
            "  const root = parsed.querySelector('[data-post-count]');" ++
            "  if (!root) return false;" ++
            "  return root.dataset.postCount === '7' && " ++
            "    root.dataset.nextCursor === 'abc' && " ++
            "    root.dataset.notThere === undefined && " ++
            "    ('postCount' in root.dataset) === true;" ++
            "})()",
        );
    }
    recordCase(res, "dom-parser-dataset", ok);
}

// 3. domparser-fragment-remove-child
fn runDomparserFragmentRemoveChild(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<p>Parsed fragment removal</p>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const parsed = new DOMParser().parseFromString('<div><span></span></div>', 'text/html');" ++
            "  const fragment = parsed.createDocumentFragment();" ++
            "  const parent = parsed.querySelector('div');" ++
            "  if (!parent) return false;" ++
            "  const child = parent.firstChild;" ++
            "  if (!child) return false;" ++
            "  let errorName = null;" ++
            "  try {" ++
            "    fragment.removeChild(child);" ++
            "  } catch (error) {" ++
            "    errorName = error.name;" ++
            "  }" ++
            "  const fragmentChild = parsed.createElement('em');" ++
            "  fragment.appendChild(fragmentChild);" ++
            "  const removedFragmentChild = fragment.removeChild(fragmentChild);" ++
            "  return errorName === 'NotFoundError' && " ++
            "    child.parentNode === parent && " ++
            "    removedFragmentChild === fragmentChild && " ++
            "    fragment.childNodes.length === 0;" ++
            "})()",
        );
    }
    recordCase(res, "domparser-fragment-remove-child", ok);
}

// 4. element-own-properties
fn runElementOwnProperties(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<form id=\"f\"><input id=\"i\" name=\"q\"><button id=\"b\">go</button></form>" ++
        "<script>" ++
        "  (function () {" ++
        "    var form = document.getElementById('f');" ++
        "    var input = document.getElementById('i');" ++
        "    var button = document.getElementById('b');" ++
        "    input.style.color = 'red';" ++
        "    form.elements.length;" ++
        "    button.popoverTargetElement = input;" ++
        "    input.popoverTargetElement = button;" ++
        "    form.addEventListener('submit', function (e) { e.preventDefault(); });" ++
        "    form.requestSubmit();" ++
        "    var nodeSlots = ['_id', '_info', '_parentIdCache', '_parentIdSeq'," ++
        "      '_attrFlatCache', '_attrFlatCacheSeq', '_typeCheckSeq'];" ++
        "    var extra = function (el) {" ++
        "      return Object.getOwnPropertyNames(el).filter(function (k) { return nodeSlots.indexOf(k) < 0; });" ++
        "    };" ++
        "    var root = document.createElement('div').attachShadow({ mode: 'open' });" ++
        "    var sheets = root.styleSheets;" ++
        "    var illegal = null;" ++
        "    try { Object.getOwnPropertyDescriptor(HTMLButtonElement.prototype, 'popoverTargetElement').get.call({}); }" ++
        "    catch (e) { illegal = e.constructor.name; }" ++
        "    globalThis.__elementReport = JSON.stringify({" ++
        "      extra: [extra(form), extra(input), extra(button), extra(root)]," ++
        "      identity: [input.style === input.style, form.elements === form.elements," ++
        "        root.styleSheets === sheets]," ++
        "      values: [input.style.color, form.elements.length, button.popoverTargetElement === input," ++
        "        input.popoverTargetElement === button]," ++
        "      tags: [Object.prototype.toString.call(input), Object.prototype.toString.call(form)," ++
        "        Object.prototype.toString.call(document.createElement('x-y'))]," ++
        "      illegal: illegal," ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__elementReport) return false;" ++
            "  const r = JSON.parse(globalThis.__elementReport);" ++
            "  return JSON.stringify(r.extra) === '[[],[],[],[]]' && " ++
            "    JSON.stringify(r.identity) === '[true,true,true]' && " ++
            "    JSON.stringify(r.values) === '[\"red\",2,true,true]' && " ++
            "    JSON.stringify(r.tags) === '[\"[object HTMLInputElement]\",\"[object HTMLFormElement]\",\"[object HTMLElement]\"]' && " ++
            "    r.illegal === 'TypeError';" ++
            "})()",
        );
    }
    recordCase(res, "element-own-properties", ok);
}

// 5. float-containment
fn runFloatContainment(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(700, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<html>" ++
            "<head><meta charset=\"utf-8\" /><title>float containment</title>" ++
            "<style>" ++
            "  body { margin: 0 }" ++
            "  section { width: 600px }" ++
            "  .f { float: left; width: 200px; height: 150px; background: #fcc }" ++
            "  .tall { float: left; width: 100px; height: 250px; background: #ccf }" ++
            "  .cl { clear: both; height: 20px; background: #cfc }" ++
            "  #tbl .cl { display: table }" ++
            "  #grid .cl { display: grid }" ++
            "  #flex .cl { display: flex }" ++
            "  #ovh .cl { display: block; overflow: hidden }" ++
            "  #fr { display: flow-root }" ++
            "</style>" ++
            "</head>" ++
            "<body>" ++
            "  <section id=\"tbl\"><div class=\"f\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"grid\"><div class=\"f\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"flex\"><div class=\"f\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"ovh\"><div class=\"f\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"two\"><div class=\"f\"></div><div class=\"tall\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"twoflip\"><div class=\"tall\"></div><div class=\"f\"></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"right\"><div class=\"f\" style=\"float:right\"></div><div class=\"cl\" style=\"clear:right\"></div></section>" ++
            "  <section id=\"crossclear\"><div class=\"f\" style=\"float:right\"></div><div class=\"cl\" style=\"clear:left\"></div></section>" ++
            "  <section id=\"innerbfc\"><div style=\"display:flow-root\"><div class=\"f\"></div></div><div class=\"cl\"></div></section>" ++
            "  <section id=\"fr\"><div class=\"f\"></div></section>" ++
            "  <section id=\"plain\"><div class=\"f\"></div></section>" ++
            "</body>" ++
            "</html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const h = (id) => Math.round(document.getElementById(id).getBoundingClientRect().height);" ++
            "  return h('tbl') === 170 && " ++
            "    h('grid') === 170 && " ++
            "    h('flex') === 170 && " ++
            "    h('ovh') === 170 && " ++
            "    h('two') === 270 && " ++
            "    h('twoflip') === 270 && " ++
            "    h('right') === 170 && " ++
            "    h('crossclear') === 20 && " ++
            "    h('innerbfc') === 170 && " ++
            "    h('fr') === 150 && " ++
            "    h('plain') === 0;" ++
            "})()",
        );
    }
    recordCase(res, "float-containment", ok);
}

// 6. float-layout-regressions
fn runFloatLayoutRegressions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #host { position: relative; width: 800px; height: 50px }" ++
            "  #menu {" ++
            "    position: absolute;" ++
            "    top: 50px;" ++
            "    left: 0;" ++
            "    width: 800px;" ++
            "    height: auto;" ++
            "    min-height: 0;" ++
            "    box-sizing: border-box;" ++
            "    padding: 40px 100px;" ++
            "    margin: 0;" ++
            "    list-style: none;" ++
            "  }" ++
            "  #menu > li { float: left; width: 25%; min-height: 220px }" ++
            "  #menu > li.tall { min-height: 280px }" ++
            "</style>" ++
            "<div id=\"host\"><ul id=\"menu\"><li>One</li><li class=\"tall\">Two</li><li>Three</li><li>Four</li></ul></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "Math.round(document.querySelector('#menu').getBoundingClientRect().height) === 360",
        );
    }
    recordCase(res, "float-layout-regressions", ok);
}

// 7. grid-abspos-static-position
fn runGridAbsposStaticPosition(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 300);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; font: 16px monospace; }" ++
            "  #g {" ++
            "    position: relative; display: grid;" ++
            "    grid: 40px 40px / 40px 40px;" ++
            "    width: 80px; height: 80px;" ++
            "    padding: 6px 10px 14px 2px;" ++
            "    border: solid; border-width: 5px 2px 3px 4px;" ++
            "  }" ++
            "  #auto { position: absolute; width: 10px; height: 10px; background: #f66; }" ++
            "  #areaed { position: absolute; grid-area: 2 / 2; width: 10px; height: 10px; background: #66f; }" ++
            "</style>" ++
            "<div id=\"g\"><div id=\"auto\"></div><div id=\"areaed\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const g = document.getElementById('g').getBoundingClientRect();" ++
            "  const auto = document.getElementById('auto').getBoundingClientRect();" ++
            "  const areaed = document.getElementById('areaed').getBoundingClientRect();" ++
            "  return Math.round(auto.x - g.x) === 6 && " ++
            "    Math.round(auto.y - g.y) === 11 && " ++
            "    Math.round(areaed.x - g.x) === 46 && " ++
            "    Math.round(areaed.y - g.y) === 51;" ++
            "})()",
        );
    }
    recordCase(res, "grid-abspos-static-position", ok);
}

// 8. grid-auto-row-content-size
fn runGridAutoRowContentSize(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; }" ++
            "  .grid { display: grid; grid-template-columns: 1fr 400px 1fr; }" ++
            "  .head { grid-column: span 3; height: 72px; background: #cde; }" ++
            "  main { grid-column: 2; grid-row: 2; }" ++
            "  .tall { height: 3000px; background: #efe; }" ++
            "  .foot { grid-column: span 3; height: 200px; background: #edc; }" ++
            "</style>" ++
            "<div class=\"grid\" id=\"fr\">" ++
            "  <div class=\"head\"></div>" ++
            "  <main id=\"fr-main\"><div class=\"tall\"></div></main>" ++
            "  <div class=\"foot\" id=\"fr-foot\"></div>" ++
            "</div>" ++
            "<div class=\"grid\" id=\"fixed\" style=\"grid-template-columns: 100px 400px 100px\">" ++
            "  <div class=\"head\"></div>" ++
            "  <main id=\"fixed-main\"><div class=\"tall\"></div></main>" ++
            "  <div class=\"foot\" id=\"fixed-foot\"></div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const read = (prefix) => {" ++
            "    const grid = document.getElementById(prefix).getBoundingClientRect();" ++
            "    const main = document.getElementById(prefix + '-main').getBoundingClientRect();" ++
            "    const foot = document.getElementById(prefix + '-foot').getBoundingClientRect();" ++
            "    return {" ++
            "      mainHeight: Math.round(main.height)," ++
            "      footTop: Math.round(foot.top - grid.top)," ++
            "    };" ++
            "  };" ++
            "  const fr = read('fr');" ++
            "  const fixed = read('fixed');" ++
            "  return fr.mainHeight === 3000 && " ++
            "    fr.footTop === 3072 && " ++
            "    fixed.mainHeight === 3000 && " ++
            "    fixed.footTop === 3072;" ++
            "})()",
        );
    }
    recordCase(res, "grid-auto-row-content-size", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDetachedHandlerIdentity(&client, res);
    runDomParserDataset(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomparserFragmentRemoveChild(&client, res);
    runElementOwnProperties(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFloatContainment(&client, res);
    runFloatLayoutRegressions(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runGridAbsposStaticPosition(&client, res);
    runGridAutoRowContentSize(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 9 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
