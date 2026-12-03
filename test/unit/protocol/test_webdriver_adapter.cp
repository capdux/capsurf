// test/unit/protocol/test_webdriver_adapter.cp
// Unit tests for CapSurf Thin WebDriver BiDi & WebDriver Classic Protocol Adapter

import { PageActor } from "../../../src/actor/page_actor.cp";
import {
    handleBidiMessage,
    handleClassicRequest,
    isWebDriverClassicPath,
    isWebDriverBidiWsPath,
    isBidiMethod,
} from "../../../src/protocol/webdriver_adapter.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;
    let actor = PageActor.init(allocator, 1024.0, 768.0)?;
    defer actor.deinit();

    // 1. BiDi session.status
    const bidi_status = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":1,\"method\":\"session.status\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_status);
    if (std.mem.indexOf(u8, bidi_status, "\"type\":\"success\"") == null) return error.BidiStatusNotSuccess;
    if (std.mem.indexOf(u8, bidi_status, "\"id\":1") == null) return error.BidiStatusMissingId;
    if (std.mem.indexOf(u8, bidi_status, "\"ready\":true") == null) return error.BidiStatusNotReady;
    if (std.mem.indexOf(u8, bidi_status, "CapSurf BiDi ready") == null) return error.BidiStatusBadMsg;

    // 2. BiDi session.new
    const bidi_new = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":2,\"method\":\"session.new\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_new);
    if (std.mem.indexOf(u8, bidi_new, "\"type\":\"success\"") == null) return error.BidiNewNotSuccess;
    if (std.mem.indexOf(u8, bidi_new, "\"sessionId\":\"capsurf-session-1\"") == null) return error.BidiNewMissingSessionId;

    // 3. BiDi browsingContext.navigate with data:text/html,
    const bidi_nav = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":3,\"method\":\"browsingContext.navigate\",\"params\":{\"context\":\"ctx-1\",\"url\":\"data:text/html,<!DOCTYPE html><html><head><title>BiDi Demo</title></head><body><h1>Hello BiDi</h1><p>Visit <a href=\\\"https://capsurf.dev\\\">CapSurf</a></p><button>Go</button></body></html>\"}}",
    )?;
    defer allocator.free(bidi_nav);
    if (std.mem.indexOf(u8, bidi_nav, "\"type\":\"success\"") == null) return error.BidiNavNotSuccess;
    if (std.mem.indexOf(u8, bidi_nav, "\"id\":3") == null) return error.BidiNavMissingId;
    if (std.mem.indexOf(u8, bidi_nav, "\"navigation\":\"nav-1\"") == null) return error.BidiNavMissingNavigation;

    // 4. BiDi browsingContext.getTree
    const bidi_tree = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":4,\"method\":\"browsingContext.getTree\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_tree);
    if (std.mem.indexOf(u8, bidi_tree, "\"context\":\"ctx-1\"") == null) return error.BidiTreeMissingCtx;
    if (std.mem.indexOf(u8, bidi_tree, "data:text/html,") == null) return error.BidiTreeMissingUrl;

    // 5. BiDi capsurf.dump (semantic_tree_text)
    const bidi_dump_sem = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":5,\"method\":\"capsurf.dump\",\"params\":{\"format\":\"semantic_tree_text\"}}",
    )?;
    defer allocator.free(bidi_dump_sem);
    if (std.mem.indexOf(u8, bidi_dump_sem, "\"type\":\"success\"") == null) return error.BidiDumpSemNotSuccess;
    if (std.mem.indexOf(u8, bidi_dump_sem, "\"format\":\"semantic_tree_text\"") == null) return error.BidiDumpSemBadFormat;
    if (std.mem.indexOf(u8, bidi_dump_sem, "heading: Hello BiDi") == null) return error.BidiDumpSemMissingHeading;
    if (std.mem.indexOf(u8, bidi_dump_sem, "button: Go") == null) return error.BidiDumpSemMissingButton;

    // 6. BiDi capsurf.dump (markdown)
    const bidi_dump_md = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":6,\"method\":\"capsurf.dump\",\"params\":{\"format\":\"markdown\"}}",
    )?;
    defer allocator.free(bidi_dump_md);
    if (std.mem.indexOf(u8, bidi_dump_md, "\"type\":\"success\"") == null) return error.BidiDumpMdNotSuccess;
    if (std.mem.indexOf(u8, bidi_dump_md, "\"format\":\"markdown\"") == null) return error.BidiDumpMdBadFormat;
    if (std.mem.indexOf(u8, bidi_dump_md, "# Hello BiDi") == null) return error.BidiDumpMdMissingHeading;
    if (std.mem.indexOf(u8, bidi_dump_md, "[CapSurf](https://capsurf.dev)") == null) return error.BidiDumpMdMissingLink;

    // 7. BiDi browsingContext.captureSemanticTree alias
    const bidi_cap_sem = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":7,\"method\":\"browsingContext.captureSemanticTree\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_cap_sem);
    if (std.mem.indexOf(u8, bidi_cap_sem, "\"type\":\"success\"") == null) return error.BidiCapSemNotSuccess;
    if (std.mem.indexOf(u8, bidi_cap_sem, "link: CapSurf") == null) return error.BidiCapSemMissingLink;

    // 8. BiDi unknown command error envelope
    const bidi_unknown = handleBidiMessage(
        allocator,
        &actor,
        "{\"id\":99,\"method\":\"vendor.doesNotExist\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_unknown);
    if (std.mem.indexOf(u8, bidi_unknown, "\"type\":\"error\"") == null) return error.BidiUnknownNotError;
    if (std.mem.indexOf(u8, bidi_unknown, "\"id\":99") == null) return error.BidiUnknownMissingId;
    if (std.mem.indexOf(u8, bidi_unknown, "\"error\":\"unknown command\"") == null) return error.BidiUnknownBadCode;

    // 9. Classic GET /status
    const cl_status = handleClassicRequest(allocator, &actor, "GET", "/status", "")?;
    defer allocator.free(cl_status);
    if (std.mem.indexOf(u8, cl_status, "\"ready\":true") == null) return error.ClassicStatusNotReady;
    if (std.mem.indexOf(u8, cl_status, "CapSurf WebDriver ready") == null) return error.ClassicStatusBadMsg;

    // 10. Classic POST /session
    const cl_session = handleClassicRequest(allocator, &actor, "POST", "/session", "{}")?;
    defer allocator.free(cl_session);
    if (std.mem.indexOf(u8, cl_session, "\"sessionId\":\"capsurf-session-1\"") == null) return error.ClassicSessionMissingId;
    if (std.mem.indexOf(u8, cl_session, "\"browserName\":\"capsurf\"") == null) return error.ClassicSessionMissingBrowser;

    // 11. Classic GET /session/{id}/title
    const cl_title = handleClassicRequest(allocator, &actor, "GET", "/session/capsurf-session-1/title", "")?;
    defer allocator.free(cl_title);
    if (!std.mem.eql(u8, cl_title, "{\"value\":\"BiDi Demo\"}")) return error.ClassicTitleMismatch;

    // 12. Classic GET /session/{id}/source
    const cl_source = handleClassicRequest(allocator, &actor, "GET", "/session/capsurf-session-1/source", "")?;
    defer allocator.free(cl_source);
    if (std.mem.indexOf(u8, cl_source, "\"value\":\"") == null) return error.ClassicSourceBadEnvelope;
    if (std.mem.indexOf(u8, cl_source, "Hello BiDi") == null) return error.ClassicSourceMissingBody;

    // 13. Classic DELETE /session/{id}
    const cl_del = handleClassicRequest(allocator, &actor, "DELETE", "/session/capsurf-session-1", "")?;
    defer allocator.free(cl_del);
    if (!std.mem.eql(u8, cl_del, "{\"value\":null}")) return error.ClassicDeleteBadEnvelope;
    if (!actor.closed) return error.ClassicDeleteDidNotCloseActor;

    // 14. BiDi session.end on a fresh actor
    let actor2 = PageActor.init(allocator, 800.0, 600.0)?;
    defer actor2.deinit();
    const bidi_end = handleBidiMessage(
        allocator,
        &actor2,
        "{\"id\":10,\"method\":\"session.end\",\"params\":{}}",
    )?;
    defer allocator.free(bidi_end);
    if (std.mem.indexOf(u8, bidi_end, "\"type\":\"success\"") == null) return error.BidiEndNotSuccess;
    if (!actor2.closed) return error.BidiEndDidNotCloseActor;

    // 15. Route classification helpers (single-port 3-protocol routing)
    if (!isWebDriverClassicPath("/status")) return error.ClassicPathStatusFalse;
    if (!isWebDriverClassicPath("/session")) return error.ClassicPathSessionFalse;
    if (!isWebDriverClassicPath("/session/capsurf-session-1")) return error.ClassicPathSessionIdFalse;
    if (!isWebDriverClassicPath("/session/capsurf-session-1/title")) return error.ClassicPathSessionTitleFalse;
    if (isWebDriverClassicPath("/json/version")) return error.ClassicPathJsonTrue;
    if (isWebDriverClassicPath("/devtools/browser")) return error.ClassicPathDevtoolsTrue;
    if (isWebDriverClassicPath("/health")) return error.ClassicPathHealthTrue;
    if (isWebDriverClassicPath("/")) return error.ClassicPathRootTrue;

    if (!isWebDriverBidiWsPath("/session")) return error.BidiWsPathSessionFalse;
    if (!isWebDriverBidiWsPath("/session/capsurf-session-1")) return error.BidiWsPathSessionIdFalse;
    if (isWebDriverBidiWsPath("/devtools/page/1")) return error.BidiWsPathDevtoolsTrue;
    if (isWebDriverBidiWsPath("/")) return error.BidiWsPathRootTrue;

    if (!isBidiMethod("{\"id\":1,\"method\":\"session.status\",\"params\":{}}")) return error.BidiMethodSessionFalse;
    if (!isBidiMethod("{\"id\":2,\"method\" : \"browsingContext.navigate\",\"params\":{}}")) return error.BidiMethodBrowsingContextFalse;
    if (!isBidiMethod("{\"id\":3,\"method\":\"capsurf.dump\",\"params\":{}}")) return error.BidiMethodCapsurfFalse;
    if (isBidiMethod("{\"id\":4,\"method\":\"Page.navigate\",\"params\":{}}")) return error.BidiMethodCdpPageTrue;
    if (isBidiMethod("{\"id\":5,\"method\":\"Runtime.evaluate\",\"params\":{}}")) return error.BidiMethodCdpRuntimeTrue;
    if (isBidiMethod("not json")) return error.BidiMethodGarbageTrue;

    std.debug.print("[PASS] test_webdriver_adapter: BiDi + Classic protocol adapter & routing verified.\n", .{});
}
