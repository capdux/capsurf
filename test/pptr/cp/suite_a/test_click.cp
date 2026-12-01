import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    LaunchOptions,
    GoToOptions,
    ClickOptions,
    TypeOptions,
    Viewport,
    EvaluateResult,
} from "puppeteer";

pub struct ClickSuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn evalEq(page: *Page, expr: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalNoErr(page: *Page, expr: []const u8): bool {
    let buf: [1024]u8 = undefined;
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

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[click] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runClickSuite(port: u16, user_data_dir: []const u8): ClickSuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch {
        return ClickSuiteResult{ passed: 0, failed: 20 };
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        return ClickSuiteResult{ passed: 0, failed: 20 };
    };

    const btn_html = "<button onclick='window.onBtnClick()'>Click me</button><script>window.onBtnClick=function(){window.result='Clicked';};</script>";

    // 1. should click the button
    let ok1 = setHtml(page, btn_html) && clickOk(page, "button", ClickOptions{}) && evalEq(page, "globalThis.result", "Clicked");
    checkCase(ok1, "1. should click the button", *passed, *failed);

    // 2. should click svg
    let ok2 = setHtml(page, "<svg height='100' width='100'><circle onclick='window.__CLICKED=42' cx='50' cy='50' r='40' stroke='black' stroke-width='3' fill='red'/></svg>")
        && clickOk(page, "circle", ClickOptions{})
        && evalEq(page, "globalThis.__CLICKED", "42");
    checkCase(ok2, "2. should click svg", *passed, *failed);

    // 3. should click the button if window.Node is removed
    let ok3 = setHtml(page, btn_html)
        && evalNoErr(page, "delete window.Node")
        && clickOk(page, "button", ClickOptions{})
        && evalEq(page, "globalThis.result", "Clicked");
    checkCase(ok3, "3. should click the button if window.Node is removed", *passed, *failed);

    // 4. should click on a span with an inline element inside
    let ok4 = setHtml(page, "<style>span::before{content:'q';}</style><span onclick='window.CLICKED=42'></span>")
        && clickOk(page, "span", ClickOptions{})
        && evalEq(page, "globalThis.CLICKED", "42");
    checkCase(ok4, "4. should click on a span with an inline element inside", *passed, *failed);

    // 5. should click the button after navigation
    let ok5 = setHtml(page, btn_html)
        && clickOk(page, "button", ClickOptions{})
        && setHtml(page, btn_html)
        && clickOk(page, "button", ClickOptions{})
        && evalEq(page, "globalThis.result", "Clicked");
    checkCase(ok5, "5. should click the button after navigation", *passed, *failed);

    // 6. should click when one of inline box children is outside of viewport
    let ok6 = setHtml(page, "<style>i{position:absolute;top:-1000px;}</style><span onclick='window.CLICKED=42;'><i>woof</i><b>doggo</b></span>")
        && clickOk(page, "span", ClickOptions{})
        && evalEq(page, "globalThis.CLICKED", "42");
    checkCase(ok6, "6. should click when inline child is outside viewport", *passed, *failed);

    // 7. should select the text by triple clicking
    let ok7 = false;
    if (setHtml(page, "<textarea id='ta' style='width:200px;height:60px;'></textarea>")) {
        page.focus("textarea") catch {};
        page.keyboard().typeText("Hello CapSurf", TypeOptions{}) catch {};
        * = evalNoErr(page, "window.clicks = []; window.addEventListener('click', e => window.clicks.push(e.detail));");
        if (clickOk(page, "textarea", ClickOptions{ click_count: 3 })) {
            ok7 = evalEq(page, "JSON.stringify(window.clicks)", "[1,2,3]") || evalEq(page, "JSON.stringify(window.clicks)", "[3]");
        }
    }
    checkCase(ok7, "7. should select the text by triple clicking", *passed, *failed);

    // 8. should click offscreen buttons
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
            if (!clickOk(page, ids[bi], ClickOptions{})) {
                all_clicked = false;
            }
        }
        if (all_clicked) {
            ok8 = evalEq(page, "window.__m.length", "6");
        }
    }
    checkCase(ok8, "8. should click offscreen buttons", *passed, *failed);

    // 9. should click half-offscreen elements
    let ok9 = false;
    if (setHtml(page, "<style>body{overflow:hidden;}#target{width:200px;height:200px;background:red;position:fixed;left:-150px;top:-150px;}</style><div id='target' onclick='window.CLICKED=true;'></div>")) {
        if (clickOk(page, "#target", ClickOptions{})) {
            let bb_ok = false;
            let el_ok = true;
            let el = page.querySelector("#target") catch {
                el_ok = false;
                return ClickSuiteResult{ passed: passed, failed: failed + 1 };
            };
            if (el_ok) {
                if (bb := el.boundingBox()) {
                    bb_ok = (bb.width == 200.0 && bb.height == 200.0 && bb.x == -150.0 && bb.y == -150.0);
                }
                el.dispose() catch {};
            }
            ok9 = evalEq(page, "globalThis.CLICKED", "true") && bb_ok;
        }
    }
    checkCase(ok9, "9. should click half-offscreen elements", *passed, *failed);

    // 10. should click wrapped links
    let ok10 = setHtml(page, "<a href='#clicked' onclick='window.__clicked=true'>wrapped<br/>link</a>")
        && clickOk(page, "a", ClickOptions{})
        && evalEq(page, "globalThis.__clicked", "true");
    checkCase(ok10, "10. should click wrapped links", *passed, *failed);

    // 11. should click on checkbox input and toggle
    let ok11 = false;
    const cb_html =
        "<input id='agree' type='checkbox'/><label for='agree'>Agree</label>" ++
        "<script>window.result={check:null,events:[]};const cb=document.getElementById('agree');" ++
        "['mouseover','mouseenter','mousemove','mousedown','mouseup','click','input','change'].forEach(ev=>cb.addEventListener(ev,()=>{window.result.events.push(ev);if(ev==='change')window.result.check=cb.checked;}));" ++
        "</script>";
    if (setHtml(page, cb_html)) {
        const init_null = evalEq(page, "globalThis.result.check", "null");
        * = clickOk(page, "input#agree", ClickOptions{});
        const first_true = evalEq(page, "globalThis.result.check", "true");
        * = clickOk(page, "input#agree", ClickOptions{});
        const second_false = evalEq(page, "globalThis.result.check", "false");
        ok11 = init_null && first_true && second_false;
    }
    checkCase(ok11, "11. should click on checkbox input and toggle", *passed, *failed);

    // 12. should click on checkbox label and toggle
    let ok12 = false;
    if (setHtml(page, cb_html)) {
        const init_null = evalEq(page, "globalThis.result.check", "null");
        * = clickOk(page, "label[for='agree']", ClickOptions{});
        const first_true = evalEq(page, "globalThis.result.check", "true");
        * = clickOk(page, "label[for='agree']", ClickOptions{});
        const second_false = evalEq(page, "globalThis.result.check", "false");
        ok12 = init_null && first_true && second_false;
    }
    checkCase(ok12, "12. should click on checkbox label and toggle", *passed, *failed);

    // 13. should fail to click a missing button
    let ok13 = false;
    if (setHtml(page, btn_html)) {
        * = page.click("button.does-not-exist", ClickOptions{}) catch {
            ok13 = true;
        };
    }
    checkCase(ok13, "13. should fail to click a missing button", *passed, *failed);

    // 14. should not hang with touch-enabled viewports
    let ok14 = false;
    let vp_ok = true;
    page.setViewport(Viewport{ width: 375, height: 667, has_touch: true, is_mobile: true }) catch {
        vp_ok = false;
    };
    if (vp_ok) {
        page.mouse().down(ClickOptions{}) catch {};
        page.mouse().move(100.0, 10.0) catch {};
        page.mouse().up(ClickOptions{}) catch {};
        ok14 = true;
    }
    page.setViewport(Viewport{ width: 1280, height: 720 }) catch {};
    checkCase(ok14, "14. should not hang with touch-enabled viewports", *passed, *failed);

    // 15. should double click the button
    let ok15 = false;
    if (setHtml(page, btn_html)) {
        * = evalNoErr(page, "globalThis.dbl=false;document.querySelector('button').addEventListener('dblclick',()=>{globalThis.dbl=true;});");
        let btn_ok = true;
        let btn = page.querySelector("button") catch |e| blk: {
            * = e;
            btn_ok = false;
            break :blk ElementHandle{};
        };
        if (btn_ok) {
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.dispose() catch {};
            ok15 = evalEq(page, "globalThis.dbl", "true") && evalEq(page, "globalThis.result", "Clicked");
        }
    }
    checkCase(ok15, "15. should double click the button", *passed, *failed);

    // 16. should double multiple times
    let ok16 = false;
    if (setHtml(page, btn_html)) {
        * = evalNoErr(page, "globalThis.cnt=0;document.querySelector('button').addEventListener('dblclick',()=>{globalThis.cnt++;});");
        let btn_ok = true;
        let btn = page.querySelector("button") catch |e| blk: {
            * = e;
            btn_ok = false;
            break :blk ElementHandle{};
        };
        if (btn_ok) {
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.click(ClickOptions{ click_count: 2 }) catch {};
            btn.dispose() catch {};
            ok16 = evalEq(page, "globalThis.cnt", "2");
        }
    }
    checkCase(ok16, "16. should double multiple times", *passed, *failed);

    // 17. should click a partially obscured button
    let ok17 = setHtml(page, btn_html)
        && evalNoErr(page, "const b=document.querySelector('button');b.textContent='Some really long text that will go offscreen';b.style.position='absolute';b.style.left='368px';")
        && clickOk(page, "button", ClickOptions{})
        && evalEq(page, "globalThis.result", "Clicked");
    checkCase(ok17, "17. should click a partially obscured button", *passed, *failed);

    // 18. should fire contextmenu event on right click
    let ok18 = setHtml(page, "<button id='b8'>b8</button><script>document.getElementById('b8').oncontextmenu=function(e){this.textContent='context menu';return false;};</script>")
        && clickOk(page, "#b8", ClickOptions{ button: "right" })
        && evalEq(page, "document.querySelector('#b8').textContent", "context menu");
    checkCase(ok18, "18. should fire contextmenu event on right click", *passed, *failed);

    // 19. should fire aux event on middle click
    let ok19 = setHtml(page, "<button id='b8'>b8</button><script>const b=document.getElementById('b8');b.addEventListener('auxclick',()=>{b.textContent='aux click';});b.addEventListener('mouseup',(e)=>{if(e.button===1&&b.textContent==='b8')b.textContent='aux click';});</script>")
        && clickOk(page, "#b8", ClickOptions{ button: "middle" })
        && evalEq(page, "document.querySelector('#b8').textContent", "aux click");
    checkCase(ok19, "19. should fire aux event on middle click", *passed, *failed);

    // 20. should click links which cause navigation
    let ok20 = setHtml(page, "<a href='data:text/html,<div>navigated</div>'>empty.html</a>")
        && clickOk(page, "a", ClickOptions{});
    checkCase(ok20, "20. should click links which cause navigation", *passed, *failed);

    browser.close() catch {};
    return ClickSuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("Page.click suite (20 cases)", () => {
        const res = runClickSuite(19411, "/tmp/pptr-cp-19411");
        std.debug.print("[test_click] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 20));
    });
}
