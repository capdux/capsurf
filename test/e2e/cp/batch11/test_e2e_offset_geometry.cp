import { CdpClient, checkCase, shouldRunCase } from "./batch11_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_offset_geometry] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: offsetParent/offsetTop/offsetLeft follow CSSOM-View
    if (shouldRunCase(case_filter, "offsetParent-offsetTop-offsetLeft-follow-cssom-view")) {
        const vp_ok = client.setViewport(800, 600);
        const set_ok = vp_ok && client.setContent(
            "<style>" ++
            "  #rel { position: relative; margin-top: 12px; border: 4px solid #999; padding: 6px; width: 300px; height: 200px }" ++
            "  #inner { margin-top: 10px; margin-left: 20px; width: 100px; height: 40px; background: #ccf }" ++
            "  #abs { position: absolute; top: 25px; left: 35px; width: 50px; height: 20px; background: #fcc }" ++
            "  #scroller { overflow: scroll; height: 100px; position: relative; margin-top: 8px }" ++
            "  #spacer { height: 200px }" ++
            "  #after { height: 30px; background: #cfc }" ++
            "  #fixed { position: fixed; top: 5px; left: 7px; width: 40px; height: 16px }" ++
            "  table { border-collapse: collapse; margin-top: 8px }" ++
            "  td { padding: 3px; border: 1px solid #000 }" ++
            "</style>" ++
            "<div id=\"first\" style=\"height: 50px\">first</div>" ++
            "<div id=\"rel\">" ++
            "  <div id=\"inner\">inner</div>" ++
            "  <div id=\"abs\">abs</div>" ++
            "</div>" ++
            "<div id=\"scroller\">" ++
            "  <div id=\"spacer\"></div>" ++
            "  <div id=\"after\">after</div>" ++
            "</div>" ++
            "<div id=\"fixed\">fixed</div>" ++
            "<div id=\"contents\" style=\"display: contents\"><span>flattened</span></div>" ++
            "<table><tr><td id=\"cell\"><span id=\"incell\">x</span></td></tr></table>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const $ = (id) => document.getElementById(id);" ++
            "  const parentId = (el) => el.offsetParent ? (el.offsetParent.id || el.offsetParent.tagName) : null;" ++
            "  const r1 = {" ++
            "    first: [parentId($('first')), $('first').offsetTop, $('first').offsetLeft]," ++
            "    rel: [parentId($('rel')), $('rel').offsetTop, $('rel').offsetLeft]," ++
            "    inner: [parentId($('inner')), $('inner').offsetTop, $('inner').offsetLeft]," ++
            "    abs: [parentId($('abs')), $('abs').offsetTop, $('abs').offsetLeft]," ++
            "    after: [parentId($('after')), $('after').offsetTop, $('after').offsetLeft]," ++
            "    fixed: [parentId($('fixed')), $('fixed').offsetTop, $('fixed').offsetLeft]," ++
            "    contents: [parentId($('contents')), $('contents').offsetTop, $('contents').offsetLeft]," ++
            "    cell: parentId($('cell'))," ++
            "    incell: parentId($('incell'))," ++
            "    body: [document.body.offsetParent, document.body.offsetTop]," ++
            "    html: [document.documentElement.offsetParent]" ++
            "  };" ++
            "  const part1 = JSON.stringify(r1) === JSON.stringify({" ++
            "    first: ['BODY', 8, 8]," ++
            "    rel: ['BODY', 70, 8]," ++
            "    inner: ['rel', 16, 26]," ++
            "    abs: ['rel', 25, 35]," ++
            "    after: ['scroller', 200, 0]," ++
            "    fixed: [null, 5, 7]," ++
            "    contents: [null, 0, 0]," ++
            "    cell: 'TABLE'," ++
            "    incell: 'cell'," ++
            "    body: [null, 0]," ++
            "    html: [null]" ++
            "  });" ++
            "  const mk = (html) => {" ++
            "    const host = document.createElement('div');" ++
            "    host.innerHTML = html;" ++
            "    document.body.appendChild(host);" ++
            "    return host;" ++
            "  };" ++
            "  const s = mk('<div id=\"st\" style=\"width:40px;height:20px;top:50px;left:50px\"></div>');" ++
            "  const stBefore = s.firstElementChild.getBoundingClientRect();" ++
            "  const r = mk('<div style=\"width:100px;height:100px\"><div id=\"rp\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');" ++
            "  const rpRect = r.firstElementChild.firstElementChild.getBoundingClientRect();" ++
            "  const rTop = r.firstElementChild.getBoundingClientRect().top;" ++
            "  const a = mk('<div style=\"width:100px\"><div id=\"ra\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');" ++
            "  const raRect = a.firstElementChild.firstElementChild.getBoundingClientRect();" ++
            "  const aTop = a.firstElementChild.getBoundingClientRect().top;" ++
            "  const part2 = stBefore.left === s.getBoundingClientRect().left" ++
            "    && stBefore.top === s.getBoundingClientRect().top" ++
            "    && Math.round(rpRect.top - rTop) === -50" ++
            "    && Math.round(raRect.top - aTop) === 0;" ++
            "  s.remove(); r.remove(); a.remove();" ++
            "  const scroller = $('scroller');" ++
            "  const after = $('after');" ++
            "  const beforeRect = after.getBoundingClientRect().top;" ++
            "  scroller.scrollTop = 150;" ++
            "  const part3 = after.offsetTop === 200 && after.getBoundingClientRect().top !== beforeRect;" ++
            "  return part1 && part2 && part3;" ++
            "})()",
        );
        checkCase(
            "e2e_offset_geometry",
            *passed,
            *failed,
            "offsetParent-offsetTop-offsetLeft-follow-cssom-view",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_offset_geometry] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
