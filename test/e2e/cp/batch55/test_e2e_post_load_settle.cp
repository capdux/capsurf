import { CdpClient, checkCase, shouldRunCase } from "./batch55_helpers";

const SETTLE_PROBE =
    "<script>" ++
    "  (function () {" ++
    "    var real = globalThis.setTimeout;" ++
    "    globalThis.__ks_zeroTurns = 0;" ++
    "    globalThis.__ks_mine = 0;" ++
    "    globalThis.setTimeout = function (fn, ms) {" ++
    "      if (!ms) globalThis.__ks_zeroTurns++;" ++
    "      return real.apply(globalThis, arguments);" ++
    "    };" ++
    "  })();" ++
    "</script>";

const SETTLE_STATIC =
    "<title>settle static</title>" ++
    "<h1 id=\"h\">static</h1>";

const SETTLE_CHAINED =
    "<title>settle chained</title>" ++
    "<h1 id=\"h\">chained</h1>" ++
    "<script>" ++
    "  window.addEventListener(\"load\", function () {" ++
    "    var el = document.getElementById(\"h\");" ++
    "    el.setAttribute(\"data-step\", \"1\");" ++
    "    globalThis.__ks_mine++;" ++
    "    setTimeout(function () {" ++
    "      el.setAttribute(\"data-step\", \"2\");" ++
    "      Promise.resolve().then(function () {" ++
    "        globalThis.__ks_mine++;" ++
    "        setTimeout(function () {" ++
    "          el.setAttribute(\"data-step\", \"3\");" ++
    "          document.title = \"SETTLED:3\";" ++
    "        }, 0);" ++
    "      });" ++
    "    }, 0);" ++
    "  });" ++
    "</script>";

const RESOURCE_QUIET_CHAIN =
    "<title>resource quiet chain</title>" ++
    "<h1 id=\"h\">quiet</h1>" ++
    "<script>" ++
    "  var el = document.getElementById(\"h\");" ++
    "  globalThis.__ks_mine++;" ++
    "  setTimeout(function () {" ++
    "    el.setAttribute(\"data-step\", \"1\");" ++
    "    globalThis.__ks_mine++;" ++
    "    setTimeout(function () {" ++
    "      el.setAttribute(\"data-step\", \"2\");" ++
    "      globalThis.__ks_mine++;" ++
    "      setTimeout(function () {" ++
    "        el.setAttribute(\"data-step\", \"3\");" ++
    "        document.title = \"RESOURCE_QUIET_SETTLED\";" ++
    "      }, 0);" ++
    "    }, 0);" ++
    "  }, 0);" ++
    "</script>";

const SETTLE_MICROTASK_CHAIN =
    "<title>settle microtask chain</title>" ++
    "<h1 id=\"h\">chain</h1>" ++
    "<script>" ++
    "  window.addEventListener(\"load\", function () {" ++
    "    var p = Promise.resolve();" ++
    "    for (var i = 0; i < 12; i++) {" ++
    "      p = p.then(function () {" ++
    "        return null;" ++
    "      });" ++
    "    }" ++
    "    p.then(function () {" ++
    "      document.getElementById(\"h\").setAttribute(\"data-step\", \"deep\");" ++
    "      document.title = \"CHAIN_SETTLED\";" ++
    "    });" ++
    "  });" ++
    "</script>";

const SETTLE_LATE_TIMER =
    "<title>settle late timer</title>" ++
    "<h1 id=\"h\">late</h1>" ++
    "<script>" ++
    "  window.addEventListener(\"load\", function () {" ++
    "    setTimeout(function () {" ++
    "      document.title = \"LATE_FIRED\";" ++
    "    }, 30000);" ++
    "    document.title = \"SETTLE_LATE_READY\";" ++
    "  });" ++
    "</script>";

const SETTLE_TIMER_TICKER =
    "<title>settle timer ticker</title>" ++
    "<h1 id=\"h\">ticker</h1>" ++
    "<script>" ++
    "  window.addEventListener(\"load\", function () {" ++
    "    function tick() {" ++
    "      globalThis.__ks_mine++;" ++
    "      setTimeout(tick, 0);" ++
    "    }" ++
    "    globalThis.__ks_mine++;" ++
    "    setTimeout(tick, 0);" ++
    "    document.title = \"TIMER_TICKER_READY\";" ++
    "  });" ++
    "</script>";

const SETTLE_MUTATION_TICKER =
    "<title>settle mutation ticker</title>" ++
    "<h1 id=\"h\">mutating</h1>" ++
    "<script>" ++
    "  window.addEventListener(\"load\", function () {" ++
    "    var n = 0;" ++
    "    function tick() {" ++
    "      n++;" ++
    "      document.getElementById(\"h\").setAttribute(\"data-tick\", String(n));" ++
    "      globalThis.__ks_mine++;" ++
    "      setTimeout(tick, 0);" ++
    "    }" ++
    "    globalThis.__ks_mine++;" ++
    "    setTimeout(tick, 0);" ++
    "    document.title = \"MUTATION_TICKER_READY\";" ++
    "  });" ++
    "</script>";

const REPORT_EXPR_PREFIX =
    "(() => {" ++
    "  const r = {" ++
    "    turns: (globalThis.__ks_zeroTurns | 0) - (globalThis.__ks_mine | 0)," ++
    "    mine: globalThis.__ks_mine | 0," ++
    "    step: (document.getElementById('h') || {}).getAttribute" ++
    "      ? document.getElementById('h').getAttribute('data-step')" ++
    "      : null," ++
    "    title: document.title" ++
    "  };";

fn runSettleCheck(client: *CdpClient, alloc: std.mem.Allocator, html_frag: []const u8, check_js: []const u8): bool {
    let full_html: std.ArrayList(u8) = .empty;
    defer full_html.deinit(alloc);
    full_html.appendSlice(alloc, SETTLE_PROBE) catch return false;
    full_html.appendSlice(alloc, html_frag) catch return false;

    if (!client.gotoDataHtml(full_html.items, 15000)) return false;

    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(alloc);
    expr.appendSlice(alloc, REPORT_EXPR_PREFIX) catch return false;
    expr.appendSlice(alloc, check_js) catch return false;
    expr.appendSlice(alloc, "})()") catch return false;

    return client.evalTrue(expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_post_load_settle] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a quiet page settles in zero macrotask turns")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_STATIC,
            "return r.mine === 0 && r.turns === 0;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "a quiet page settles in zero macrotask turns", ok);
    }

    if (shouldRunCase(case_filter, "work chained off load still fully settles before load fires")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_CHAINED,
            "return r.step === '3' && r.title === 'SETTLED:3' && r.turns > 0 && r.turns <= 4;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "work chained off load still fully settles before load fires", ok);
    }

    if (shouldRunCase(case_filter, "the local resource quiet window drains chained pre-load tasks")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            RESOURCE_QUIET_CHAIN,
            "return r.step === '3' && r.title === 'RESOURCE_QUIET_SETTLED';",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "the local resource quiet window drains chained pre-load tasks", ok);
    }

    if (shouldRunCase(case_filter, "a deep microtask chain still lands before load fires")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_MICROTASK_CHAIN,
            "return r.step === 'deep' && r.title === 'CHAIN_SETTLED' && r.turns <= 1;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "a deep microtask chain still lands before load fires", ok);
    }

    if (shouldRunCase(case_filter, "an outstanding long timer does not buy settle turns")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_LATE_TIMER,
            "return r.title === 'SETTLE_LATE_READY' && r.turns <= 1;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "an outstanding long timer does not buy settle turns", ok);
    }

    if (shouldRunCase(case_filter, "a self-rescheduling ticker without mutations does not extend the settle")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_TIMER_TICKER,
            "return r.title === 'TIMER_TICKER_READY' && r.turns <= 1;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "a self-rescheduling ticker without mutations does not extend the settle", ok);
    }

    if (shouldRunCase(case_filter, "indefinite mutations are bounded by the pass cap")) {
        const ok = runSettleCheck(
            *client,
            alloc,
            SETTLE_MUTATION_TICKER,
            "return r.title === 'MUTATION_TICKER_READY' && r.turns > 0 && r.turns <= 4;",
        );
        checkCase("e2e_post_load_settle", *passed, *failed, "indefinite mutations are bounded by the pass cap", ok);
    }

    std.debug.print("[e2e_post_load_settle] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
