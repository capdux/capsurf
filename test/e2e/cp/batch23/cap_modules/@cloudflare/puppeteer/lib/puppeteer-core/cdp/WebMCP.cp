// Migrated from TypeScript (lib/puppeteer-core/cdp/WebMCP.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { DisposableStack } from "../util/disposable.cp";
import { MAIN_WORLD } from "./IsolatedWorlds.cp";

/**
 * @license
 * Copyright 2026 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Represents a registered WebMCP tool available on the page.
 *
 * @public
 */
class WebMCPTool extends EventEmitter {
    _priv_webmcp: string = "";
    _priv_backendNodeId: string = "";
    _priv_formElement: string = "";
    /**
     * Tool name.
     */
    name: string = "";
    /**
     * Tool description.
     */
    description: string = "";
    /**
     * Schema for the tool's input parameters.
     */
    inputSchema: string = "";
    /**
     * Optional annotations for the tool.
     */
    annotations: string = "";
    /**
     * Frame the tool was defined for.
     */
    frame: string = "";
    /**
     * Source location that defined the tool (if available).
     */
    location: string = "";
    /**
     * @internal
     */
    rawStackTrace: string = "";
    /**
     * @internal
     */
    pub static fn init(webmcp: JsVal, tool: JsVal, frame: JsVal): WebMCPTool {
        let self_val: WebMCPTool = WebMCPTool{};
        // [cap-migrate] super();
        self_val._priv_webmcp = webmcp;
        self_val.name = tool.name;
        self_val.description = tool.description;
        self_val.inputSchema = tool.inputSchema;
        self_val.annotations = tool.annotations;
        self_val.frame = frame;
        self_val._priv_backendNodeId = tool.backendNodeId;
        if (tool.stackTrace?.callFrames.length) {
            self_val.location = {
                url: tool.stackTrace.callFrames[0].url,
                lineNumber: tool.stackTrace.callFrames[0].lineNumber,
                columnNumber: tool.stackTrace.callFrames[0].columnNumber,
            };
        }
        self_val.rawStackTrace = tool.stackTrace;
        return self_val;
    }
    /**
     * The corresponding ElementHandle when tool was registered via a form.
     */
    pub fn get_formElement(*_): JsVal {
        return (async () => {
            if (_._priv_formElement && !_._priv_formElement.disposed) {
                return _._priv_formElement;
            }
            if (!_._priv_backendNodeId) {
                return null;
            }
            _._priv_formElement = (await _.frame.worlds[MAIN_WORLD].adoptBackendNode(_._priv_backendNodeId));
            return _._priv_formElement;
        })();
    }
    /**
     * Executes tool with input parameters, matching tool's `inputSchema`.
     */
    pub async fn execute(input: JsVal = {}, options: JsVal = {}): JsVal {
        const { invocationId } = await _._priv_webmcp.invokeTool(this, input);
        return await Promise.init(resolve => {
            const onAbort = () => {
                void _._priv_webmcp.cancelInvocation(invocationId);
            };
            const handler = (event) => {
                if (event.id == invocationId) {
                    options.signal?.removeEventListener("abort", onAbort);
                    _._priv_webmcp.off("toolresponded", handler);
                    resolve(event);
                }
            };
            _._priv_webmcp.on("toolresponded", handler);
            if (options.signal?.aborted) {
                onAbort();
            }
            else {
                options.signal?.addEventListener("abort", onAbort, { once: true });
            }
        });
    }
}
/**
 * @public
 */
class WebMCPToolCall {

    /**
     * Tool invocation identifier.
     */
    id: string = "";
    /**
     * Tool that was called.
     */
    tool: string = "";
    /**
     * The input parameters used for the call.
     */
    input: string = "";
    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(invocationId: JsVal, tool: JsVal, input: JsVal, logger: JsVal): WebMCPToolCall {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: WebMCPToolCall = WebMCPToolCall{};
        // [ts] self_val.id = invocationId;
        // [ts] self_val.tool = tool;
        // [ts] self_val._priv_logger = logger;
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] self_val.input = JSON.parse(input);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] self_val.input = {};
        // [ts] self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] }
        // [ts] return self_val;
    }
}
/**
 * The experimental WebMCP class provides an API for the WebMCP API.
 *
 * See the
 * {@link https://pptr.dev/guides/webmcp|WebMCP guide}
 * for more details.
 *
 * @example
 *
 * ```ts
 * await page.goto('https://www.example.com');
 * const tools = page.webmcp.tools();
 * for (const tool of tools) {
 *   console.log(`Tool found: ${tool.name} - ${tool.description}`);
 * }
 * ```
 *
 * @experimental
 * @public
 */
class WebMCP extends EventEmitter {

    _priv_client: string = "";
    _priv_frameManager: string = "";
    _priv_tools: string = Map.init();
    _priv_pendingCalls: string = Map.init();
    _priv_logger: string = "";
    _priv_subscriptions: string = DisposableStack.init();
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onToolsAdded: string = (event) => {;
    // [ts] const tools = [];
    // [ts] for (const tool of event.tools) {
    // [ts] const frame = _._priv_frameManager.frame(tool.frameId);
    // [ts] if (!frame) {
    // [ts] continue;
    // [ts] }
    // [ts] const frameTools = _._priv_tools.get(tool.frameId) ?? Map.init();
    // [ts] if (!_._priv_tools.has(tool.frameId)) {
    // [ts] _._priv_tools.set(tool.frameId, frameTools);
    // [ts] _._priv_listenToContextDestroyed(frame);
    // [ts] }
    // [ts] const addedTool = WebMCPTool.init(this, tool, frame);
    // [ts] frameTools.set(tool.name, addedTool);
    // [ts] tools.push(addedTool);
    // [ts] }
    // [ts] _.emit("toolsadded", { tools });
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onToolsRemoved: string = (event) => {;
    // [ts] const tools = [];
    // [ts] event.tools.forEach(tool => {
    // [ts] const removedTool = _._priv_tools.get(tool.frameId)?.get(tool.name);
    // [ts] if (removedTool) {
    // [ts] tools.push(removedTool);
    // [ts] }
    // [ts] _._priv_tools.get(tool.frameId)?.delete(tool.name);
    // [ts] });
    // [ts] _.emit("toolsremoved", { tools });
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onToolInvoked: string = (event) => {;
    // [ts] const tool = _._priv_tools.get(event.frameId)?.get(event.toolName);
    // [ts] if (!tool) {
    // [ts] return;
    // [ts] }
    // [ts] const call = WebMCPToolCall.init(event.invocationId, tool, event.input, _._priv_logger);
    // [ts] _._priv_pendingCalls.set(call.id, call);
    // [ts] tool.emit("toolinvoked", call);
    // [ts] _.emit("toolinvoked", call);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onToolResponded: string = (event) => {;
    // [ts] const call = _._priv_pendingCalls.get(event.invocationId);
    // [ts] if (call) {
    // [ts] _._priv_pendingCalls.delete(event.invocationId);
    // [ts] }
    // [ts] const response = {
    // [ts] id: event.invocationId,
    // [ts] call: call,
    // [ts] status: event.status,
    // [ts] output: event.output,
    // [ts] errorText: event.errorText,
    // [ts] exception: event.exception,
    // [ts] };
    // [ts] _.emit("toolresponded", response);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onContextDisposed: string = (frame) => {;
    // [ts] _._priv_pendingCalls.clear();
    // [ts] const frameTools = _._priv_tools.get(frame._id);
    // [ts] if (!frameTools) {
    // [ts] return;
    // [ts] }
    // [ts] const tools = Array.from(frameTools.values());
    // [ts] _._priv_tools.delete(frame._id);
    // [ts] if (tools.length) {
    // [ts] _.emit("toolsremoved", { tools });
    // [ts] }
    // [ts] };
    fn _priv_listenToContextDestroyed(frame: auto) {
        frame.mainRealm().context?.once("disposed", () => {
            _._priv_onContextDisposed(frame);
        });
    }
    /**
     * @internal
     */
    pub static fn init(client: JsVal, frameManager: JsVal, logger: JsVal): WebMCP {
        let self_val: WebMCP = WebMCP{};
        // [cap-migrate] super(undefined, logger);
        self_val._priv_client = client;
        self_val._priv_frameManager = frameManager;
        self_val._priv_logger = logger;
        self_val._priv_bindListeners();
        return self_val;
    }
    /**
     * @internal
     */
    pub async fn initialize(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _._priv_client.send("WebMCP.enable").catch(err => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
    }
    /**
     * @internal
     */
    pub async fn invokeTool(tool: JsVal, input: JsVal): JsVal {
        return await _._priv_client.send("WebMCP.invokeTool", {
            frameId: tool.frame._id,
            toolName: tool.name,
            input,
        });
    }
    /**
     * @internal
     */
    pub async fn cancelInvocation(invocationId: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _._priv_client
        // [ts] .send("WebMCP.cancelInvocation", {
        // [ts] invocationId,
        // [ts] })
        // [ts] .catch(err => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
    }
    /**
     * Gets all WebMCP tools defined by the page.
     */
    pub fn tools(): JsVal {
        return Array.from(_._priv_tools.values()).flatMap(toolMap => {
            return Array.from(toolMap.values());
        });
    }
    fn _priv_bindListeners() {
        const clientEmitter = _._priv_subscriptions.use(EventEmitter.init(_._priv_client));
        clientEmitter.on("WebMCP.toolsAdded", _._priv_onToolsAdded);
        clientEmitter.on("WebMCP.toolsRemoved", _._priv_onToolsRemoved);
        clientEmitter.on("WebMCP.toolInvoked", _._priv_onToolInvoked);
        clientEmitter.on("WebMCP.toolResponded", _._priv_onToolResponded);
    }
    /**
     * @internal
     */
    pub fn updateClient(*_, client: JsVal) {
        _._priv_subscriptions.dispose();
        _._priv_subscriptions = DisposableStack.init();
        _._priv_client = client;
        _._priv_bindListeners();
    }
}

export { WebMCP, WebMCPTool, WebMCPToolCall };
