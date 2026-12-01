import { CdpClient, checkCase, shouldRunCase } from "./batch77_helpers";

const HTML: []const u8 =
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
    "</html>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_float_containment] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a cleared child and a flow-root box both contain their floats")) {
        const vp_ok = client.setViewport(700, 600);
        const set_ok = vp_ok && client.setContent(HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const h = (id) => Math.round(document.getElementById(id).getBoundingClientRect().height);" ++
            "  return h('tbl') === 170" ++
            "    && h('grid') === 170" ++
            "    && h('flex') === 170" ++
            "    && h('ovh') === 170" ++
            "    && h('two') === 270" ++
            "    && h('twoflip') === 270" ++
            "    && h('right') === 170" ++
            "    && h('crossclear') === 20" ++
            "    && h('innerbfc') === 170" ++
            "    && h('fr') === 150" ++
            "    && h('plain') === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_float_containment",
            *passed,
            *failed,
            "a cleared child and a flow-root box both contain their floats",
            ok,
        );
    }

    std.debug.print("[e2e_float_containment] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
