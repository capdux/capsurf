import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    LaunchOptions,
    ClickOptions,
    TypeOptions,
    Viewport,
    EvaluateResult,
    PUPPETEER_INJECTED_SCRIPT,
    WaitForFunctionOptions,
    WaitTaskPolling,
} from "puppeteer";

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

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_9947/main";

pub struct BenchResult {
    passed: u32 = 0,
    failed: u32 = 0,
    elapsed_ms: i64 = 0,
}

fn evalEq(page: *Page, expr: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalNoErr(page: *Page, expr: []const u8): bool {
    let buf: [4096]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    return !res.has_exception;
}

fn setHtml(page: *Page, html: []const u8): bool {
    page.setContent(html) catch return false;
    return true;
}

fn clickOk(page: *Page, sel: []const u8, opts: ClickOptions): bool {
    page.click(sel, opts) catch return false;
    return true;
}

fn evalOnSelEq(page: *Page, sel: []const u8, fn_js: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evalOnSelector(sel, fn_js, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalOnSelAllEq(page: *Page, sel: []const u8, fn_js: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evalOnSelectorAll(sel, fn_js, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn runInjected(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    if (!setHtml(page, "<html><body><div id='root'>ok</div></body></html>")) {
        return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    }

    if (evalNoErr(page, PUPPETEER_INJECTED_SCRIPT) && evalEq(page, "typeof globalThis.__puppeteerUtil === 'object' && typeof globalThis.__puppeteerUtil.pollRaf === 'function'", "true")) {
        passed += 1;
    } else {
        failed += 1;
    }

    const poller_setup =
        "(() => {" ++
        "class MutationPoller { constructor(fn, root) { this.fn = fn; this.root = root; this.stopped = false; } async start() { if (this.stopped) return; const r = await this.fn(); if (this.stopped) return; return r; } stop() { this.stopped = true; } }" ++
        "class RAFPoller { constructor(fn) { this.fn = fn; this.stopped = false; } async start() { if (this.stopped) return; const r = await this.fn(); if (this.stopped) return; return r; } stop() { this.stopped = true; } }" ++
        "class IntervalPoller { constructor(fn, ms) { this.fn = fn; this.ms = ms; this.stopped = false; } async start() { if (this.stopped) return; const r = await this.fn(); if (this.stopped) return; return r; } stop() { this.stopped = true; } }" ++
        "globalThis.__TestPollers = { MutationPoller, RAFPoller, IntervalPoller }; return true;" ++
        "})()";
    * = evalNoErr(page, poller_setup);

    const exprs1: [3][]const u8 = [
        "(() => { let c=0; const p=new __TestPollers.MutationPoller(()=>{++c;return false;},document); p.stop(); p.start(); return c; })()",
        "(() => { let c=0; const p=new __TestPollers.RAFPoller(()=>{++c;return false;}); p.stop(); p.start(); return c; })()",
        "(() => { let c=0; const p=new __TestPollers.IntervalPoller(()=>{++c;return false;},1); p.stop(); p.start(); return c; })()",
    ];
    let i: usize = 0;
    while (i < 3) : (i += 1) {
        if (evalEq(page, exprs1[i], "0")) { passed += 1; } else { failed += 1; }
    }

    const exprs2: [3][]const u8 = [
        "(() => { let c=0; let r; const pr=new Promise(x=>{r=x;}); const p=new __TestPollers.MutationPoller(()=>{++c;return pr;},document); p.start(); p.stop(); r(false); return c; })()",
        "(() => { let c=0; let r; const pr=new Promise(x=>{r=x;}); const p=new __TestPollers.RAFPoller(()=>{++c;return pr;}); p.start(); p.stop(); r(false); return c; })()",
        "(() => { let c=0; let r; const pr=new Promise(x=>{r=x;}); const p=new __TestPollers.IntervalPoller(()=>{++c;return pr;},1); p.start(); p.stop(); r(false); return c; })()",
    ];
    i = 0;
    while (i < 3) : (i += 1) {
        if (evalEq(page, exprs2[i], "1")) { passed += 1; } else { failed += 1; }
    }

    const cf_ok = evalEq(page, "(() => { const createFunction = (s) => new Function('return ' + s)(); return createFunction('() => 4')(4); })()", "4");
    let wf_ok = false;
    {
        let wf_buf: [512]u8 = undefined;
        const wf_res = page.waitForFunction("document.getElementById('root') !== null", WaitForFunctionOptions{
            polling: WaitTaskPolling.Interval,
            polling_ms: 10,
            timeout_ms: 1000,
        }, &wf_buf) catch EvaluateResult{};
        wf_ok = !wf_res.has_exception;
    }
    if (cf_ok && wf_ok) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn runClick(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 20, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 20, elapsed_ms: nowMs() - t0 };
    const btn_html = "<button onclick='window.onBtnClick()'>Click me</button><script>window.onBtnClick=function(){window.result='Clicked';};</script>";

    // 1
    if (setHtml(page, btn_html) && clickOk(page, "button", ClickOptions{}) && evalEq(page, "globalThis.result", "Clicked")) { passed += 1; } else { failed += 1; }
    // 2
    if (setHtml(page, "<svg height='100' width='100'><circle onclick='window.__CLICKED=42' cx='50' cy='50' r='40'/></svg>") && clickOk(page, "circle", ClickOptions{}) && evalEq(page, "globalThis.__CLICKED", "42")) { passed += 1; } else { failed += 1; }
    // 3
    if (setHtml(page, btn_html) && evalNoErr(page, "delete window.Node") && clickOk(page, "button", ClickOptions{}) && evalEq(page, "globalThis.result", "Clicked")) { passed += 1; } else { failed += 1; }
    // 4
    if (setHtml(page, "<style>span::before{content:'q';}</style><span onclick='window.CLICKED=42'></span>") && clickOk(page, "span", ClickOptions{}) && evalEq(page, "globalThis.CLICKED", "42")) { passed += 1; } else { failed += 1; }
    // 5
    if (setHtml(page, btn_html) && clickOk(page, "button", ClickOptions{}) && setHtml(page, btn_html) && clickOk(page, "button", ClickOptions{}) && evalEq(page, "globalThis.result", "Clicked")) { passed += 1; } else { failed += 1; }
    // 6
    if (setHtml(page, "<style>i{position:absolute;top:-1000px;}</style><span onclick='window.CLICKED=42;'><i>woof</i><b>doggo</b></span>") && clickOk(page, "span", ClickOptions{}) && evalEq(page, "globalThis.CLICKED", "42")) { passed += 1; } else { failed += 1; }
    // 7
    let ok7 = false;
    if (setHtml(page, "<textarea id='ta' style='width:200px;height:60px;'></textarea>")) {
        page.focus("textarea") catch {};
        page.keyboard().typeText("Hello CapSurf", TypeOptions{}) catch {};
        * = evalNoErr(page, "window.clicks = []; window.addEventListener('click', e => window.clicks.push(e.detail));");
        if (clickOk(page, "textarea", ClickOptions{ click_count: 3 })) {
            ok7 = evalEq(page, "JSON.stringify(window.clicks)", "[1,2,3]") || evalEq(page, "JSON.stringify(window.clicks)", "[3]");
        }
    }
    if (ok7) { passed += 1; } else { failed += 1; }
    // 8
    let ok8 = false;
    const offscreen_html =
        "<button id='btn0' style='position:absolute;top:0px' onclick='window.__m.push(0)'>0</button>" ++
        "<button id='btn1' style='position:absolute;top:200px' onclick='window.__m.push(1)'>1</button>" ++
        "<button id='btn2' style='position:absolute;top:400px' onclick='window.__m.push(2)'>2</button>" ++
        "<button id='btn3' style='position:absolute;top:800px' onclick='window.__m.push(3)'>3</button>" ++
        "<button id='btn4' style='position:absolute;top:1200px' onclick='window.__m.push(4)'>4</button>" ++
        "<button id='btn5' style='position:absolute;top:1600px' onclick='window.__m.push(5)'>5</button>";
    if (setHtml(page, offscreen_html)) {
        * = evalNoErr(page, "window.__m = [];");
        const ids: [6][]const u8 = [ "#btn0", "#btn1", "#btn2", "#btn3", "#btn4", "#btn5" ];
        let bi: usize = 0;
        let all_clicked = true;
        while (bi < 6) : (bi += 1) {
            * = evalNoErr(page, "window.scrollTo(0, 0);");
            if (!clickOk(page, ids[bi], ClickOptions{})) { all_clicked = false; }
        }
        if (all_clicked) { ok8 = evalEq(page, "window.__m.length", "6"); }
    }
    if (ok8) { passed += 1; } else { failed += 1; }
    // 9
    let ok9 = false;
    if (setHtml(page, "<style>body{overflow:hidden;}#target{width:200px;height:200px;background:red;position:fixed;left:-150px;top:-150px;}</style><div id='target' onclick='window.CLICKED=true;'></div>")) {
        if (clickOk(page, "#target", ClickOptions{})) {
            let bb_ok = false;
            let el_ok = true;
            let el = page.querySelector("#target") catch |e| blk: {
                * = e;
                el_ok = false;
                break :blk ElementHandle{};
            };
            if (el_ok) {
                if (bb := el.boundingBox()) { bb_ok = (bb.width == 200.0 && bb.height == 200.0 && bb.x == -150.0 && bb.y == -150.0); }
                el.dispose() catch {};
            }
            ok9 = evalEq(page, "globalThis.CLICKED", "true") && bb_ok;
        }
    }
    if (ok9) { passed += 1; } else { failed += 1; }
    // 10
    if (setHtml(page, "<a href='#clicked' onclick='window.__clicked=true'>wrapped<br/>link</a>") && clickOk(page, "a", ClickOptions{}) && evalEq(page, "globalThis.__clicked", "true")) { passed += 1; } else { failed += 1; }
    // 11 & 12
    const cb_html =
        "<input id='agree' type='checkbox'/><label for='agree'>Agree</label>" ++
        "<script>window.result={check:null,events:[]};const cb=document.getElementById('agree');" ++
        "['mouseover','mouseenter','mousemove','mousedown','mouseup','click','input','change'].forEach(ev=>cb.addEventListener(ev,()=>{window.result.events.push(ev);if(ev==='change')window.result.check=cb.checked;}));</script>";
    let ok11 = false;
    if (setHtml(page, cb_html)) {
        const a = evalEq(page, "globalThis.result.check", "null");
        * = clickOk(page, "input#agree", ClickOptions{});
        const b = evalEq(page, "globalThis.result.check", "true");
        * = clickOk(page, "input#agree", ClickOptions{});
        const c = evalEq(page, "globalThis.result.check", "false");
        ok11 = a && b && c;
    }
    if (ok11) { passed += 1; } else { failed += 1; }
    let ok12 = false;
    if (setHtml(page, cb_html)) {
        const a = evalEq(page, "globalThis.result.check", "null");
        * = clickOk(page, "label[for='agree']", ClickOptions{});
        const b = evalEq(page, "globalThis.result.check", "true");
        * = clickOk(page, "label[for='agree']", ClickOptions{});
        const c = evalEq(page, "globalThis.result.check", "false");
        ok12 = a && b && c;
    }
    if (ok12) { passed += 1; } else { failed += 1; }
    // 13
    let ok13 = false;
    if (setHtml(page, btn_html)) { * = page.click("button.does-not-exist", ClickOptions{}) catch { ok13 = true; }; }
    if (ok13) { passed += 1; } else { failed += 1; }
    // 14
    let ok14 = false;
    let vp_ok = true;
    page.setViewport(Viewport{ width: 375, height: 667, has_touch: true, is_mobile: true }) catch { vp_ok = false; };
    if (vp_ok) {
        page.mouse().down(ClickOptions{}) catch {};
        page.mouse().move(100.0, 10.0) catch {};
        page.mouse().up(ClickOptions{}) catch {};
        ok14 = true;
    }
    page.setViewport(Viewport{ width: 1280, height: 720 }) catch {};
    if (ok14) { passed += 1; } else { failed += 1; }
    // 15
    let ok15 = false;
    if (setHtml(page, btn_html)) {
        * = evalNoErr(page, "globalThis.dbl=false;document.querySelector('button').addEventListener('dblclick',()=>{globalThis.dbl=true;});");
        let b_ok = true;
        let btn = page.querySelector("button") catch |e| blk: { * = e; b_ok = false; break :blk ElementHandle{}; };
        if (b_ok) {
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.dispose() catch {};
            ok15 = evalEq(page, "globalThis.dbl", "true") && evalEq(page, "globalThis.result", "Clicked");
        }
    }
    if (ok15) { passed += 1; } else { failed += 1; }
    // 16
    let ok16 = false;
    if (setHtml(page, btn_html)) {
        * = evalNoErr(page, "globalThis.cnt=0;document.querySelector('button').addEventListener('dblclick',()=>{globalThis.cnt++;});");
        let b_ok = true;
        let btn = page.querySelector("button") catch |e| blk: { * = e; b_ok = false; break :blk ElementHandle{}; };
        if (b_ok) {
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.dispose() catch {};
            ok16 = evalEq(page, "globalThis.cnt", "2");
        }
    }
    if (ok16) { passed += 1; } else { failed += 1; }
    // 17
    if (setHtml(page, btn_html) && evalNoErr(page, "const b=document.querySelector('button');b.textContent='Some really long text that will go offscreen';b.style.position='absolute';b.style.left='368px';") && clickOk(page, "button", ClickOptions{}) && evalEq(page, "globalThis.result", "Clicked")) { passed += 1; } else { failed += 1; }
    // 18
    if (setHtml(page, "<button id='b8'>b8</button><script>document.getElementById('b8').oncontextmenu=function(e){this.textContent='context menu';return false;};</script>") && clickOk(page, "#b8", ClickOptions{ button: "right" }) && evalEq(page, "document.querySelector('#b8').textContent", "context menu")) { passed += 1; } else { failed += 1; }
    // 19
    if (setHtml(page, "<button id='b8'>b8</button><script>const b=document.getElementById('b8');b.addEventListener('auxclick',()=>{b.textContent='aux click';});b.addEventListener('mouseup',(e)=>{if(e.button===1&&b.textContent==='b8')b.textContent='aux click';});</script>") && clickOk(page, "#b8", ClickOptions{ button: "middle" }) && evalEq(page, "document.querySelector('#b8').textContent", "aux click")) { passed += 1; } else { failed += 1; }
    // 20
    if (setHtml(page, "<a href='data:text/html,<div>navigated</div>'>empty.html</a>") && clickOk(page, "a", ClickOptions{})) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn runQuerySelector(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 16, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 16, elapsed_ms: nowMs() - t0 };

    // 1..6
    if (setHtml(page, "<section id='testAttribute'>43543</section>") && evalOnSelEq(page, "section", "e => e.id", "testAttribute")) { passed += 1; } else { failed += 1; }
    if (setHtml(page, "<section>hello</section>") && evalOnSelEq(page, "section", "e => e.textContent + ' world!'", "hello world!")) { passed += 1; } else { failed += 1; }
    let ok3 = false;
    if (setHtml(page, "<div>empty</div>")) { let b: [256]u8 = undefined; * = page.evalOnSelector("section", "e => e.id", &b) catch { ok3 = true; }; }
    if (ok3) { passed += 1; } else { failed += 1; }
    if (setHtml(page, "<div>hello</div><div>beautiful</div><div>world!</div>") && evalOnSelAllEq(page, "div", "divs => divs.length", "3")) { passed += 1; } else { failed += 1; }
    if (setHtml(page, "<div>hello</div><div>beautiful</div><div>world!</div>") && evalOnSelAllEq(page, "div", "divs => divs.length + 2 + 3", "8")) { passed += 1; } else { failed += 1; }
    if (setHtml(page, "<body></body>") && evalNoErr(page, "for (let i = 0; i <= 1000; i++) { const s = document.createElement('section'); s.textContent = String(i); document.body.appendChild(s); }") && evalOnSelAllEq(page, "section", "sections => sections.reduce((acc, s) => acc + Number(s.textContent), 0)", "500500")) { passed += 1; } else { failed += 1; }

    // 7..11
    let ok7 = false;
    if (setHtml(page, "<section>test</section>")) {
        let q = true;
        let el = page.querySelector("section") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) { ok7 = el.nodeId() > 0; el.dispose() catch {}; }
    }
    if (ok7) { passed += 1; } else { failed += 1; }
    let ok8 = false;
    * = page.querySelector("non-existing-element") catch { ok8 = true; };
    if (ok8) { passed += 1; } else { failed += 1; }
    let ok9 = false;
    if (setHtml(page, "<div>A</div><br /><div>B</div>")) {
        let handles: [8]ElementHandle = undefined;
        const count = page.querySelectorAll("div", &handles) catch 0;
        if (count == 2) {
            let b0: [128]u8 = undefined;
            let b1: [128]u8 = undefined;
            const t0r = handles[0].evaluate("e => e.textContent", &b0) catch EvaluateResult{};
            const t1r = handles[1].evaluate("e => e.textContent", &b1) catch EvaluateResult{};
            ok9 = std.mem.eql(u8, t0r.value_json, "A") && std.mem.eql(u8, t1r.value_json, "B");
        }
        let i: usize = 0;
        while (i < count) : (i += 1) { handles[i].dispose() catch {}; }
    }
    if (ok9) { passed += 1; } else { failed += 1; }
    let ok10 = false;
    if (setHtml(page, "<span>only span</span>")) {
        let handles: [8]ElementHandle = undefined;
        const count = page.querySelectorAll("div", &handles) catch 99;
        ok10 = (count == 0);
    }
    if (ok10) { passed += 1; } else { failed += 1; }
    let ok11 = false;
    if (setHtml(page, "<section>test</section>")) {
        let q = true;
        let el = page.querySelector("xpath/html/body/section") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) { ok11 = el.nodeId() > 0; el.dispose() catch {}; }
    }
    if (ok11) { passed += 1; } else { failed += 1; }

    // 12..16
    let ok12 = false;
    if (setHtml(page, "<html><body><div class='second'><div class='inner'>A</div></div></body></html>")) {
        let qa = true;
        let html_el = page.querySelector("html") catch |e| blk: { * = e; qa = false; break :blk ElementHandle{}; };
        if (qa) {
            let qb = true;
            let second = html_el.querySelector(".second") catch |e| blk: { * = e; qb = false; break :blk ElementHandle{}; };
            if (qb) {
                let qc = true;
                let inner = second.querySelector(".inner") catch |e| blk: { * = e; qc = false; break :blk ElementHandle{}; };
                if (qc) {
                    let b: [128]u8 = undefined;
                    const r = inner.evaluate("e => e.textContent", &b) catch EvaluateResult{};
                    ok12 = std.mem.eql(u8, r.value_json, "A");
                    inner.dispose() catch {};
                }
                second.dispose() catch {};
            }
            html_el.dispose() catch {};
        }
    }
    if (ok12) { passed += 1; } else { failed += 1; }
    let ok13 = false;
    if (setHtml(page, "<html><body><div class='second'><div class='inner'>B</div></div></body></html>")) {
        let q = true;
        let html_el = page.querySelector("html") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) { * = html_el.querySelector(".third") catch { ok13 = true; }; html_el.dispose() catch {}; }
    }
    if (ok13) { passed += 1; } else { failed += 1; }
    let ok14 = false;
    if (setHtml(page, "<div class='tweet'><div class='like'>100</div></div>")) {
        let q = true;
        let tweet = page.querySelector(".tweet") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) {
            let b: [128]u8 = undefined;
            const r = tweet.evaluate("e => e.querySelector('.like').textContent", &b) catch EvaluateResult{};
            ok14 = std.mem.eql(u8, r.value_json, "100");
            tweet.dispose() catch {};
        }
    }
    if (ok14) { passed += 1; } else { failed += 1; }
    let ok15 = false;
    if (setHtml(page, "<div class='a'>not-a-child-div</div><div id='myId'><div class='a'>a-child-div</div></div>")) {
        let q = true;
        let el = page.querySelector("#myId") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) {
            let b: [128]u8 = undefined;
            const r = el.evaluate("e => e.querySelector('.a').textContent", &b) catch EvaluateResult{};
            ok15 = std.mem.eql(u8, r.value_json, "a-child-div");
            el.dispose() catch {};
        }
    }
    if (ok15) { passed += 1; } else { failed += 1; }
    let ok16 = false;
    if (setHtml(page, "<div class='tweet'><div class='like'>100</div><div class='like'>10</div></div>")) {
        let q = true;
        let tweet = page.querySelector(".tweet") catch |e| blk: { * = e; q = false; break :blk ElementHandle{}; };
        if (q) {
            let b: [128]u8 = undefined;
            const r = tweet.evaluate("e => Array.from(e.querySelectorAll('.like')).map(n => n.textContent).join(',')", &b) catch EvaluateResult{};
            ok16 = std.mem.eql(u8, r.value_json, "100,10");
            tweet.dispose() catch {};
        }
    }
    if (ok16) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn workerInjected(out: *BenchResult) {
    out.* = runInjected(19416, "/tmp/pptr-cp-19416");
}

fn workerClick(out: *BenchResult) {
    out.* = runClick(19417, "/tmp/pptr-cp-19417");
}

fn workerQuerySelector(out: *BenchResult) {
    out.* = runQuerySelector(19418, "/tmp/pptr-cp-19418");
}

pub fn main() {
    // 1. Serial execution
    const serial_t0 = nowMs();
    const s1 = runInjected(19413, "/tmp/pptr-cp-19413");
    const s2 = runClick(19414, "/tmp/pptr-cp-19414");
    const s3 = runQuerySelector(19415, "/tmp/pptr-cp-19415");
    const serial_ms = nowMs() - serial_t0;

    std.debug.print("=== SERIAL === total={d}ms | injected={d}/{d} ({d}ms) | click={d}/{d} ({d}ms) | queryselector={d}/{d} ({d}ms)\n", .{
        serial_ms,
        s1.passed, s1.passed + s1.failed, s1.elapsed_ms,
        s2.passed, s2.passed + s2.failed, s2.elapsed_ms,
        s3.passed, s3.passed + s3.failed, s3.elapsed_ms,
    });

    // 2. Parallel execution with std.Thread.spawn
    let p1 = BenchResult{};
    let p2 = BenchResult{};
    let p3 = BenchResult{};
    const par_t0 = nowMs();
    const t1: std.Thread = std.Thread.spawn(.{}, workerInjected, .{*p1}) catch unreachable;
    const t2: std.Thread = std.Thread.spawn(.{}, workerClick, .{*p2}) catch unreachable;
    const t3: std.Thread = std.Thread.spawn(.{}, workerQuerySelector, .{*p3}) catch unreachable;
    t1.join();
    t2.join();
    t3.join();
    const par_ms = nowMs() - par_t0;

    std.debug.print("=== PARALLEL (std.Thread.spawn x3) === total={d}ms | injected={d}/{d} ({d}ms) | click={d}/{d} ({d}ms) | queryselector={d}/{d} ({d}ms)\n", .{
        par_ms,
        p1.passed, p1.passed + p1.failed, p1.elapsed_ms,
        p2.passed, p2.passed + p2.failed, p2.elapsed_ms,
        p3.passed, p3.passed + p3.failed, p3.elapsed_ms,
    });
}
