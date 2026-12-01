import { CdpClient, checkCase, shouldRunCase, nowMs, appendJsonEscaped } from "./batch23_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_bridged_intrinsic_proto] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page-code-cannot-reach-v8-intrinsic-prototypes-through-a-bridged-proto")) {
        const en_res = client.send("Runtime.enable", "{}") catch "";
        const en_ok = en_res.len > 0 && std.mem.indexOf(u8, en_res, "\"error\"") == null;
        if (en_res.len > 0) alloc.free(en_res);

        const markup =
            "<!doctype html><title>t</title><script>" ++
            "window.__v8Object = { a: 1 };" ++
            "window.__v8Array = [1, 2];" ++
            "window.__v8Function = function () {};" ++
            "window.__observe = function (errors, boa) {" ++
            "  setTimeout(function () {" ++
            "    var marks = [({}).ksObj, ({}).ksDef, [].ksArr, (function () {}).ksFn];" ++
            "    console.log(\"ks-proto \" + JSON.stringify(marks.map(String).concat(boa, errors)));" ++
            "  }, 0);" ++
            "};" ++
            "var s = document.createElement(\"script\");" ++
            "s.textContent = " ++
            "\"var errors = [];\\n\" +" ++
            "\"function attempt(fn) { try { fn(); } catch (e) { errors.push(String(e)); } }\\n\" +" ++
            "\"attempt(function () { window.__v8Object.__proto__.ksObj = \\\"obj\\\"; });\\n\" +" ++
            "\"attempt(function () { Object.defineProperty(window.__v8Object.__proto__, \\\"ksDef\\\", { value: \\\"def\\\", configurable: true }); });\\n\" +" ++
            "\"attempt(function () { window.__v8Array.__proto__.ksArr = \\\"arr\\\"; });\\n\" +" ++
            "\"attempt(function () { window.__v8Function.__proto__.ksFn = \\\"fn\\\"; });\\n\" +" ++
            "\"window.__observe(errors.join(\\\" | \\\"), [({}).ksObj, ({}).ksDef, [].ksArr, (function () {}).ksFn].map(String).join(\\\",\\\"));\";" ++
            "document.head.appendChild(s);" ++
            "</script>";

        let ok = false;
        if (en_ok) {
            let pbuf: std.ArrayList(u8) = .empty;
            defer pbuf.deinit(alloc);
            const p_ok = (blk: {
                pbuf.appendSlice(alloc, "{\"frameId\":\"") catch break :blk false;
                appendJsonEscaped(alloc, *pbuf, client.targetId()) catch break :blk false;
                pbuf.appendSlice(alloc, "\",\"html\":\"") catch break :blk false;
                appendJsonEscaped(alloc, *pbuf, markup) catch break :blk false;
                pbuf.appendSlice(alloc, "\"}") catch break :blk false;
                break :blk true;
            });
            const set_id = if (p_ok) (client.sendRaw(client.sessionId(), "Page.setDocumentContent", pbuf.items) catch 0) else 0;
            if (set_id > 0) {
                const deadline = nowMs() + 20000;
                while (nowMs() < deadline) {
                    const frame = client.recvFrame() orelse break;
                    const is_proto = std.mem.indexOf(u8, frame, "\"Runtime.consoleAPICalled\"") != null &&
                        std.mem.indexOf(u8, frame, "ks-proto ") != null;
                    if (is_proto) {
                        ok = std.mem.indexOf(
                            u8,
                            frame,
                            "[\\\"undefined\\\",\\\"undefined\\\",\\\"undefined\\\",\\\"undefined\\\",\\\"obj,def,arr,fn\\\",\\\"\\\"]",
                        ) != null;
                        alloc.free(frame);
                        break;
                    }
                    alloc.free(frame);
                }
            }
        }
        checkCase(
            "e2e_boa_bridged_intrinsic_proto",
            *passed,
            *failed,
            "page-code-cannot-reach-v8-intrinsic-prototypes-through-a-bridged-proto",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "intrinsic-constructors-reached-through-a-bridged-value-map-to-boa-s-own")) {
        const html =
            "<!doctype html><title>t</title><script>" ++
            "window.__v8IntrinsicTruth = function () {" ++
            "  return JSON.stringify([" ++
            "    String(Function.prototype.ksFnProto)," ++
            "    String(Function.prototype.constructor.ksFnCtor)," ++
            "  ]);" ++
            "};" ++
            "</script>";

        let ok = false;
        if (client.setContent(html)) {
            const ok1 = client.evalTrue(
                "(() => {" ++
                "  const errors = [];" ++
                "  const attempt = (fn) => { try { fn(); } catch (e) { errors.push(String(e)); } };" ++
                "  attempt(() => { document.createElement.constructor.prototype.ksFnProto = 'fnp'; });" ++
                "  attempt(() => { document.createElement.constructor.ksFnCtor = 'ctor'; });" ++
                "  const el = document.createElement('div');" ++
                "  el.setAttribute('data-k', 'v');" ++
                "  const a = [" ++
                "    String((function () {}).ksFnProto)," ++
                "    String(Function.ksFnCtor)," ++
                "    el.tagName," ++
                "    el.getAttribute('data-k')," ++
                "    document.createElement('span').tagName," ++
                "    errors.join(' | ')," ++
                "  ];" ++
                "  return a[0] === 'fnp' && a[1] === 'ctor' && a[2] === 'DIV' && a[3] === 'v' && a[4] === 'SPAN' && a[5] === '';" ++
                "})()",
            );
            const ok2 = client.evalTrue(
                "(() => {" ++
                "  const b = JSON.parse(window.__v8IntrinsicTruth());" ++
                "  return b[0] === 'undefined' && b[1] === 'undefined';" ++
                "})()",
            );
            ok = ok1 && ok2;
        }
        checkCase(
            "e2e_boa_bridged_intrinsic_proto",
            *passed,
            *failed,
            "intrinsic-constructors-reached-through-a-bridged-value-map-to-boa-s-own",
            ok,
        );
    }

    std.debug.print("[e2e_boa_bridged_intrinsic_proto] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
