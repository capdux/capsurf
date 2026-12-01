import { CdpClient, checkCase, shouldRunCase } from "./batch2_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dom_rect] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: DOMRect / DOMRectReadOnly / DOMRectList / Range rects
    if (shouldRunCase(case_filter, "dom-rect-shape-and-layout")) {
        let ok1 = false;
        const html1 =
            "<div id=\"box\" style=\"width: 30px; height: 20px\"></div>" ++
            "<script>" ++
            "const r = new DOMRect(10, 20, -4, 5);" ++
            "const before = [r.left, r.right, r.top, r.bottom];" ++
            "r.width = 6;" ++
            "const box = document.getElementById(\"box\").getBoundingClientRect();" ++
            "window.__rect = {" ++
            "  before, after: [r.left, r.right]," ++
            "  json: new DOMRectReadOnly(1, 2, 3, 4).toJSON()," ++
            "  from: DOMRect.fromRect({ x: 7 }).x," ++
            "  tag: Object.prototype.toString.call(new DOMRectReadOnly())," ++
            "  readOnly: (() => { const ro = new DOMRectReadOnly(1); ro.x = 9; return ro.x; })()," ++
            "  layout: [box instanceof DOMRect, box instanceof DOMRectReadOnly, box.width, box.height]" ++
            "};" ++
            "const list = document.getElementById(\"box\").getClientRects();" ++
            "const range = document.createRange();" ++
            "range.selectNodeContents(document.getElementById(\"box\"));" ++
            "const rangeList = range.getClientRects();" ++
            "const attempt = (f) => { try { f(); return \"none\"; } catch (e) { return e.constructor.name; } };" ++
            "window.__shape = {" ++
            "  ownKeys: [Object.keys(r), Object.keys(list)]," ++
            "  protoKeys: Object.keys(DOMRectReadOnly.prototype)," ++
            "  list: [list instanceof DOMRectList, list.length, list.item(0) === list[0], list.item(1)," ++
            "    Object.prototype.toString.call(list), [...list].length]," ++
            "  range: [rangeList instanceof DOMRectList, rangeList.length," ++
            "    range.getBoundingClientRect() instanceof DOMRect," ++
            "    document.createRange().getBoundingClientRect() instanceof DOMRect]," ++
            "  fromRect: [Object.hasOwn(DOMRect, \"fromRect\"), DOMRectReadOnly.fromRect.length," ++
            "    DOMRect.fromRect() instanceof DOMRect]," ++
            "  illegal: [" ++
            "    attempt(() => new DOMRectList())," ++
            "    attempt(() => Object.getOwnPropertyDescriptor(DOMRectReadOnly.prototype, \"x\").get.call({}))," ++
            "    attempt(() => DOMRectList.prototype.item.call({}, 0))" ++
            "  ]" ++
            "};" ++
            "</script>";

        if (client.setContent(html1)) {
            const rect_ok = client.evalTrue(
                "(() => {" ++
                "  const a = window.__rect;" ++
                "  return a && JSON.stringify(a.before) === '[6,10,20,25]'" ++
                "    && JSON.stringify(a.after) === '[10,16]'" ++
                "    && JSON.stringify(a.json) === JSON.stringify({x:1,y:2,width:3,height:4,top:2,right:4,bottom:6,left:1})" ++
                "    && a.from === 7" ++
                "    && a.tag === '[object DOMRectReadOnly]'" ++
                "    && a.readOnly === 1" ++
                "    && JSON.stringify(a.layout) === '[true,true,30,20]';" ++
                "})()",
            );
            const shape_ok = client.evalTrue(
                "(() => {" ++
                "  const s = window.__shape;" ++
                "  return s && JSON.stringify(s.ownKeys) === '[[],[\"0\"]]'" ++
                "    && JSON.stringify(s.protoKeys) === '[\"x\",\"y\",\"width\",\"height\",\"top\",\"right\",\"bottom\",\"left\",\"toJSON\"]'" ++
                "    && JSON.stringify(s.list) === '[true,1,true,null,\"[object DOMRectList]\",1]'" ++
                "    && JSON.stringify(s.range) === '[true,1,true,true]'" ++
                "    && JSON.stringify(s.fromRect) === '[true,0,true]'" ++
                "    && JSON.stringify(s.illegal) === '[\"TypeError\",\"TypeError\",\"TypeError\"]';" ++
                "})()",
            );
            ok1 = rect_ok && shape_ok;
        }
        checkCase("e2e_dom_rect", *passed, *failed, "dom-rect-shape-and-layout", ok1);
    }

    // Case 2: DOMRect negative dimensions & mutability checks
    if (shouldRunCase(case_filter, "dom-rect-negative-dimensions")) {
        let ok2 = false;
        if (client.setContent("<div id=\"neg\"></div>")) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const r = new DOMRect(100, 50, -30, -10);" ++
                "  return r.left === 70 && r.right === 100 && r.top === 40 && r.bottom === 50;" ++
                "})()",
            );
        }
        checkCase("e2e_dom_rect", *passed, *failed, "dom-rect-negative-dimensions", ok2);
    }

    std.debug.print("[e2e_dom_rect] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
