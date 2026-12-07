// test/e2e/cp/test_direct_cdp_e2e_batch41.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 41 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. anchor-invalid-url-protocol (test/e2e/anchor-invalid-url-protocol.e2e.test.ts)
//   2. anchor-positioning-parsing (test/e2e/anchor-positioning-parsing.e2e.test.ts)
//   3. anonymous-block-style-flush (test/e2e/anonymous-block-style-flush.e2e.test.ts)
//   4. attr-type-url (test/e2e/attr-type-url.e2e.test.ts)
//   5. checkbox-remove-attribute-ns (test/e2e/checkbox-remove-attribute-ns.e2e.test.ts)
//   6. children-options-sameobject (test/e2e/children-options-sameobject.e2e.test.ts)
//   7. classic-regex-globals (test/e2e/classic-regex-globals.e2e.test.ts)
//   8. css-highlight-api (test/e2e/css-highlight-api.e2e.test.ts)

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
// 1. anchor-invalid-url-protocol
// ---------------------------------------------------------------------------

fn runAnchorInvalidUrlProtocol(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<p>Invalid URL components</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const href = \"http://example.com:80:\";\n" ++
            "  const anchor = document.createElement(\"a\");\n" ++
            "  const area = document.createElement(\"area\");\n" ++
            "  anchor.setAttribute(\"href\", href);\n" ++
            "  area.setAttribute(\"href\", href);\n" ++
            "  return anchor.protocol === \":\" && area.protocol === \":\";\n" ++
            "})()",
        );
    }
    recordCase(res, "anchor-invalid-url-protocol", ok);
}

// ---------------------------------------------------------------------------
// 2. anchor-positioning-parsing
// ---------------------------------------------------------------------------

const ANCHOR_POSITIONING_HTML =
    "<div id=\"target\" style=\"\n" ++
    "    position: absolute;\n" ++
    "    line-height: 20px;\n" ++
    "    width: anchor-size(--anchor width, 40px);\n" ++
    "    min-height: anchor-size(--anchor height, 20px);\n" ++
    "    max-width: anchor-size(--anchor width, 30px);\n" ++
    "    margin-left: anchor-size(--anchor inline, 5px);\n" ++
    "    left: anchor(--anchor right, 10px);\n" ++
    "    top: anchor(--anchor bottom, 10px);\n" ++
    "  \">target</div>\n" ++
    "  <div id=\"inset\" style=\"position: absolute; left: 0; top: anchor-size(--anchor height, 30px)\">inset</div>\n" ++
    "  <div id=\"calc\" style=\"position: absolute; width: calc(anchor-size(--anchor width, 30px) + 1px)\">calc</div>";

fn runAnchorPositioningParsing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(ANCHOR_POSITIONING_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const target = document.getElementById(\"target\");\n" ++
            "  const inset = document.getElementById(\"inset\");\n" ++
            "  const calc = document.getElementById(\"calc\");\n" ++
            "  const targetRect = target.getBoundingClientRect();\n" ++
            "  const insetRect = inset.getBoundingClientRect();\n" ++
            "  return target.style.width === \"anchor-size(--anchor width, 40px)\" &&\n" ++
            "    targetRect.x === 15 && targetRect.y === 10 && targetRect.width === 30 && targetRect.height === 20 &&\n" ++
            "    insetRect.x === 0 && insetRect.y === 30 &&\n" ++
            "    calc.getBoundingClientRect().width > 0;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    recordCase(res, "anchor-positioning-parsing", ok);
}

// ---------------------------------------------------------------------------
// 3. anonymous-block-style-flush
// ---------------------------------------------------------------------------

const RED_8X8_PNG =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC";

fn runAnonymousBlockStyleFlush(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>@keyframes nudge { to { transform: translateY(10px) } }" ++
            " #anim { animation: nudge 7s infinite alternate }</style>" ++
            "<div id=anim>animated</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue("typeof document.getElementById(\"anim\").getBoundingClientRect().width === \"number\"");
    }
    if (ok) {
        ok = client.evalTrue("typeof document.getElementById(\"anim\").getBoundingClientRect().width === \"number\"");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.body.innerHTML = '<img id=img width=64 height=64 src=\"" ++ RED_8X8_PNG ++ "\"><div>block</div>';\n" ++
            "  const rect = document.getElementById(\"img\").getBoundingClientRect();\n" ++
            "  return rect.width === 64 && rect.height === 64;\n" ++
            "})()",
        );
    }
    recordCase(res, "anonymous-block-style-flush", ok);
}

// ---------------------------------------------------------------------------
// 4. attr-type-url
// ---------------------------------------------------------------------------

const ATTR_TYPE_URL_HTML =
    "<style>\n" ++
    "  #t {\n" ++
    "    --url: attr(data-u type(<url>));\n" ++
    "    --url-fallback: attr(data-u type(<url>), none);\n" ++
    "    --number: attr(data-n type(<number>));\n" ++
    "  }\n" ++
    "</style><div id=t data-u='url(\"https://example.test/a.png\")' data-n=\"3\"></div>";

fn runAttrTypeUrl(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(ATTR_TYPE_URL_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = document.getElementById(\"t\");\n" ++
            "  if (!el) return false;\n" ++
            "  const cs = getComputedStyle(el);\n" ++
            "  return cs.getPropertyValue(\"--url\") === \"\" &&\n" ++
            "    cs.getPropertyValue(\"--url-fallback\") === \"none\" &&\n" ++
            "    cs.getPropertyValue(\"--number\") === \"3\";\n" ++
            "})()",
        );
    }
    recordCase(res, "attr-type-url", ok);
}

// ---------------------------------------------------------------------------
// 5. checkbox-remove-attribute-ns
// ---------------------------------------------------------------------------

fn runCheckboxRemoveAttributeNs(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<input id=\"dirty\" type=\"checkbox\" checked><input id=\"clean\" type=\"checkbox\" checked>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const dirty = document.querySelector(\"#dirty\");\n" ++
            "  const clean = document.querySelector(\"#clean\");\n" ++
            "  dirty.checked = true;\n" ++
            "  dirty.removeAttributeNS(null, \"checked\");\n" ++
            "  clean.removeAttributeNS(null, \"checked\");\n" ++
            "  return dirty.checked === true &&\n" ++
            "    dirty.matches(\":checked\") === true &&\n" ++
            "    clean.checked === false &&\n" ++
            "    clean.matches(\":checked\") === false;\n" ++
            "})()",
        );
    }
    recordCase(res, "checkbox-remove-attribute-ns", ok);
}

// ---------------------------------------------------------------------------
// 6. children-options-sameobject
// ---------------------------------------------------------------------------

const CHILDREN_OPTIONS_HTML =
    "<!doctype html><title>t</title>\n" ++
    "<ul id=u><li>a</li>text<li>b</li></ul>\n" ++
    "<select id=s><option>A</option><optgroup><option>B</option></optgroup></select>";

fn runChildrenOptionsSameobject(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CHILDREN_OPTIONS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const u = document.getElementById(\"u\");\n" ++
            "  const s = document.getElementById(\"s\");\n" ++
            "  if (!u || !(s instanceof HTMLSelectElement)) return false;\n" ++
            "  const kids = u.children;\n" ++
            "  const opts = s.options;\n" ++
            "  const beforeOk = kids.length === 2 && opts.length === 2 && s.length === 2;\n" ++
            "  const li = document.createElement(\"li\");\n" ++
            "  li.textContent = \"c\";\n" ++
            "  u.appendChild(li);\n" ++
            "  const firstChild = u.firstElementChild;\n" ++
            "  if (!firstChild) return false;\n" ++
            "  firstChild.remove();\n" ++
            "  const group = s.querySelector(\"optgroup\");\n" ++
            "  if (!group) return false;\n" ++
            "  group.appendChild(document.createElement(\"option\"));\n" ++
            "  const same = u.children === kids && s.options === opts;\n" ++
            "  const kidTexts = Array.from(kids, (e) => e.textContent);\n" ++
            "  return beforeOk && same &&\n" ++
            "    kidTexts.length === 2 && kidTexts[0] === \"b\" && kidTexts[1] === \"c\" &&\n" ++
            "    u.firstElementChild?.textContent === \"b\" &&\n" ++
            "    u.childElementCount === 2 &&\n" ++
            "    opts.length === 3 && s.length === 3;\n" ++
            "})()",
        );
    }
    recordCase(res, "children-options-sameobject", ok);
}

// ---------------------------------------------------------------------------
// 7. classic-regex-globals
// ---------------------------------------------------------------------------

const CLASSIC_REGEX_CASE1_HTML =
    "<!doctype html><title>t</title>\n" ++
    "<script>\n" ++
    "  var xss = /[<>'\"]/, half = 4 / 2;\n" ++
    "  var experiments = {}, WIDTH, B = window.lib = { ready: true };\n" ++
    "  function later() { return /}/.test(\"}\"); }\n" ++
    "</script>\n" ++
    "<script>\n" ++
    "  document.title = JSON.stringify([window.B === B, !!(window.B && window.B.ready), typeof window.later, \"WIDTH\" in window, half]);\n" ++
    "</script>";

const CLASSIC_REGEX_CASE2_HTML =
    "<!doctype html><title>t</title>\n" ++
    "<script>!function(){var of=g(4),x=of/2;function s(e){var t=e+1;return t/2}var k=5;function g(n){return n}}();</script>\n" ++
    "<script>var of=4;var a=of/2;function f(){return 1}var b=a/3;var c=1;</script>\n" ++
    "<script>\n" ++
    "  var s = document.createElement(\"script\");\n" ++
    "  s.textContent = \"var o2 = { in: 4 }; var a2 = o2.in/2; function f2() { return 1 } var b2 = a2/3; window.ran2 = 1;\";\n" ++
    "  document.head.appendChild(s);\n" ++
    "  (function done() {\n" ++
    "    if (!window.ran2) return setTimeout(done, 10);\n" ++
    "    document.title = JSON.stringify([typeof window.k, typeof window.f, typeof window.b, typeof window.f2, typeof window.b2]);\n" ++
    "  })();\n" ++
    "</script>";

const CLASSIC_REGEX_CASE3_HTML =
    "<!doctype html><title>t</title>\n" ++
    "<script>var ratio = \"50\" / 2, R2 = 1; function afterDivision() { return ratio; }</script>\n" ++
    "<script>var q = \"8\" / 2; function scoped(n) { var h = n / 2; var local = h; return local; }</script>\n" ++
    "<script>\n" ++
    "  document.title = JSON.stringify([typeof window.afterDivision, window.R2, scoped(4), \"local\" in window]);\n" ++
    "</script>";

fn runClassicRegexGlobals(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CLASSIC_REGEX_CASE1_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "document.title === JSON.stringify([true, true, \"function\", true, 2])",
        );
    }
    if (ok) {
        ok = client.setContent(CLASSIC_REGEX_CASE2_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.title.startsWith(\"[\")")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "document.title === JSON.stringify([\"undefined\", \"function\", \"number\", \"function\", \"number\"])",
        );
    }
    if (ok) {
        ok = client.setContent(CLASSIC_REGEX_CASE3_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "document.title === JSON.stringify([\"function\", 1, 2, false])",
        );
    }
    recordCase(res, "classic-regex-globals", ok);
}

// ---------------------------------------------------------------------------
// 8. css-highlight-api
// ---------------------------------------------------------------------------

const CSS_HIGHLIGHT_API_HTML =
    "<p id=\"p\">hello</p>\n" ++
    "<script>\n" ++
    "  const range = document.createRange();\n" ++
    "  range.selectNodeContents(document.getElementById(\"p\"));\n" ++
    "  const hl = new Highlight(range);\n" ++
    "  CSS.highlights.set(\"search\", hl);\n" ++
    "  let rejected = false;\n" ++
    "  try { CSS.highlights.set(\"bad\", {}); } catch (e) { rejected = e instanceof TypeError; }\n" ++
    "  window.__hl = JSON.stringify({\n" ++
    "    size: hl.size,\n" ++
    "    has: hl.has(range),\n" ++
    "    priority: hl.priority,\n" ++
    "    type: hl.type,\n" ++
    "    same: CSS.highlights.get(\"search\") === hl,\n" ++
    "    registry: CSS.highlights instanceof HighlightRegistry,\n" ++
    "    fromPoint: CSS.highlights.highlightsFromPoint(0, 0).length,\n" ++
    "    rejected,\n" ++
    "  });\n" ++
    "</script>";

fn runCssHighlightApi(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CSS_HIGHLIGHT_API_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(window.__hl || \"null\");\n" ++
            "  return !!r && r.size === 1 && r.has === true && r.priority === 0 &&\n" ++
            "    r.type === \"highlight\" && r.same === true && r.registry === true &&\n" ++
            "    r.fromPoint === 0 && r.rejected === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "css-highlight-api", ok);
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
    runAnchorInvalidUrlProtocol(&client, res);
    runAnchorPositioningParsing(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAnonymousBlockStyleFlush(&client, res);
    runAttrTypeUrl(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCheckboxRemoveAttributeNs(&client, res);
    runChildrenOptionsSameobject(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runClassicRegexGlobals(&client, res);
    runCssHighlightApi(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 41 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
