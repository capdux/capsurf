// Migrated from TypeScript (lib/puppeteer-core/api/HTTPRequest.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { isString } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { typedArrayToBase64 } from "../util/encoding.cp";

/**
 * The default cooperative request interception resolution priority
 *
 * @public
 */
const DEFAULT_INTERCEPT_RESOLUTION_PRIORITY = 0;
/**
 * Represents an HTTP request sent by a page.
 * @remarks
 *
 * Whenever the page sends a request, such as for a network resource, the
 * following events are emitted by Puppeteer's `page`:
 *
 * - `request`: emitted when the request is issued by the page.
 *
 * - `requestfinished` - emitted when the response body is downloaded and the
 *   request is complete.
 *
 * If request fails at some point, then instead of `requestfinished` event the
 * `requestfailed` event is emitted.
 *
 * All of these events provide an instance of `HTTPRequest` representing the
 * request that occurred:
 *
 * ```
 * page.on('request', request => ...)
 * ```
 *
 * NOTE: HTTP Error responses, such as 404 or 503, are still successful
 * responses from HTTP standpoint, so request will complete with
 * `requestfinished` event.
 *
 * If request gets a 'redirect' response, the request is successfully finished
 * with the `requestfinished` event, and a new request is issued to a
 * redirected url.
 *
 * @public
 */
class HTTPRequest {

    /**
     * @internal
     */
    _interceptionId: string = "";
    /**
     * @internal
     */
    _failureText: string = null;
    /**
     * @internal
     */
    _response: string = null;
    /**
     * @internal
     */
    _fromMemoryCache: string = false;
    /**
     * @internal
     */
    _redirectChain: string = [];
    // TODO(cap-migrate): refine TS class member
    // [ts] /**
    // [ts] * @internal
    // [ts] */
    // [ts] interception: string = {;
    // [ts] enabled: false,
    // [ts] handled: false,
    // [ts] handlers: [],
    // [ts] resolutionState: {
    // [ts] action: InterceptResolutionAction.None,
    // [ts] },
    // [ts] requestOverrides: {},
    // [ts] response: null,
    // [ts] abortReason: null,
    // [ts] };
    /**
     * @internal
     */
    pub static fn init(): HTTPRequest { return HTTPRequest{}; }
    /**
     * The `ContinueRequestOverrides` that will be used
     * if the interception is allowed to continue (ie, `abort()` and
     * `respond()` aren't called).
     */
    pub fn continueRequestOverrides(): JsVal {
        return _.interception.requestOverrides;
    }
    /**
     * The `ResponseForRequest` that gets used if the
     * interception is allowed to respond (ie, `abort()` is not called).
     */
    pub fn responseForRequest(): JsVal {
        return _.interception.response;
    }
    /**
     * The most recent reason for aborting the request
     */
    pub fn abortErrorReason(): JsVal {
        return _.interception.abortReason;
    }
    /**
     * An InterceptResolutionState object describing the current resolution
     * action and priority.
     *
     * InterceptResolutionState contains:
     * action: InterceptResolutionAction
     * priority?: number
     *
     * InterceptResolutionAction is one of: `abort`, `respond`, `continue`,
     * `disabled`, `none`, or `already-handled`.
     */
    pub fn interceptResolutionState(): JsVal {
        if (!_.interception.enabled) {
            return { action: InterceptResolutionAction.Disabled };
        }
        if (_.interception.handled) {
            return { action: InterceptResolutionAction.AlreadyHandled };
        }
        return { ..._.interception.resolutionState };
    }
    /**
     * Is `true` if the intercept resolution has already been handled,
     * `false` otherwise.
     */
    pub fn isInterceptResolutionHandled(): JsVal {
        return _.interception.handled;
    }
    /**
     * Adds an async request handler to the processing queue.
     * Deferred handlers are not guaranteed to execute in any particular order,
     * but they are guaranteed to resolve before the request interception
     * is finalized.
     */
    pub fn enqueueInterceptAction(*_, pendingHandler: JsVal) {
        _.interception.handlers.push(pendingHandler);
    }
    /**
     * Awaits pending interception handlers and then decides how to fulfill
     * the request interception.
     */
    pub async fn finalizeInterceptions(*_): JsVal {
        await _.interception.handlers.reduce((promiseChain, interceptAction) => {
            return promiseChain.then(interceptAction);
        }, Promise.resolve());
        _.interception.handlers = [];
        const { action } = _.interceptResolutionState();
        switch (action) {
                "abort" => {
                return await _._abort(_.interception.abortReason);
            },
                "respond" => {
                if (_.interception.response == null) {
                    return; // TODO(cap-migrate): throw -> error return (throw new Error('Response is missing for the interception');)
                }
                return await _._respond(_.interception.response);
            },
                "continue" => {
                return await _._continue(_.interception.requestOverrides);
            }
        }
    }
    /**
     * @internal
     */
    pub fn verifyInterception() {
        assert(_.interception.enabled, "Request Interception is not enabled!");
        assert(!_.interception.handled, "Request is already handled!");
    }
    /**
     * Continues request with optional request overrides.
     *
     * @example
     *
     * ```ts
     * await page.setRequestInterception(true);
     * page.on('request', request => {
     *   // Override headers
     *   const headers = Object.assign({}, request.headers(), {
     *     foo: 'bar', // set "foo" header
     *     origin: undefined, // remove "origin" header
     *   });
     *   request.continue({headers});
     * });
     * ```
     *
     * @param overrides - optional overrides to apply to the request.
     * @param priority - If provided, intercept is resolved using cooperative
     * handling rules. Otherwise, intercept is resolved immediately.
     *
     * @remarks
     *
     * To use this, request interception should be enabled with
     * {@link Page.setRequestInterception}.
     *
     * Exception is immediately thrown if the request interception is not enabled.
     */
    pub async fn continue(*_, overrides: JsVal = {}, priority: f64): JsVal {
        _.verifyInterception();
        if (!_.canBeIntercepted()) {
            return;
        }
        if (priority == null) {
            return await _._continue(overrides);
        }
        _.interception.requestOverrides = overrides;
        if (_.interception.resolutionState.priority == null ||
            priority > _.interception.resolutionState.priority) {
            _.interception.resolutionState = {
                action: InterceptResolutionAction.Continue,
                priority,
            };
            return;
        }
        if (priority == _.interception.resolutionState.priority) {
            if (_.interception.resolutionState.action == "abort" ||
                _.interception.resolutionState.action == "respond") {
                return;
            }
            _.interception.resolutionState.action =
                InterceptResolutionAction.Continue;
        }
        return;
    }
    /**
     * Fulfills a request with the given response.
     *
     * @example
     * An example of fulfilling all requests with 404 responses:
     *
     * ```ts
     * await page.setRequestInterception(true);
     * page.on('request', request => {
     *   request.respond({
     *     status: 404,
     *     contentType: 'text/plain',
     *     body: 'Not Found!',
     *   });
     * });
     * ```
     *
     * NOTE: Mocking responses for dataURL requests is not supported.
     * Calling `request.respond` for a dataURL request is a noop.
     *
     * @param response - the response to fulfill the request with.
     * @param priority - If provided, intercept is resolved using
     * cooperative handling rules. Otherwise, intercept is resolved
     * immediately.
     *
     * @remarks
     *
     * To use this, request
     * interception should be enabled with {@link Page.setRequestInterception}.
     *
     * Exception is immediately thrown if the request interception is not enabled.
     */
    pub async fn respond(*_, response: JsVal, priority: f64): JsVal {
        _.verifyInterception();
        if (!_.canBeIntercepted()) {
            return;
        }
        if (priority == null) {
            return await _._respond(response);
        }
        _.interception.response = response;
        if (_.interception.resolutionState.priority == null ||
            priority > _.interception.resolutionState.priority) {
            _.interception.resolutionState = {
                action: InterceptResolutionAction.Respond,
                priority,
            };
            return;
        }
        if (priority == _.interception.resolutionState.priority) {
            if (_.interception.resolutionState.action == "abort") {
                return;
            }
            _.interception.resolutionState.action =
                InterceptResolutionAction.Respond;
        }
    }
    /**
     * Aborts a request.
     *
     * @param errorCode - optional error code to provide.
     * @param priority - If provided, intercept is resolved using
     * cooperative handling rules. Otherwise, intercept is resolved
     * immediately.
     *
     * @remarks
     *
     * To use this, request interception should be enabled with
     * {@link Page.setRequestInterception}. If it is not enabled, this method will
     * throw an exception immediately.
     */
    pub async fn abort(*_, errorCode: string = "failed", priority: f64): JsVal {
        _.verifyInterception();
        if (!_.canBeIntercepted()) {
            return;
        }
        const errorReason = errorReasons[errorCode];
        assert(errorReason, "Unknown error code: " + errorCode);
        if (priority == null) {
            return await _._abort(errorReason);
        }
        _.interception.abortReason = errorReason;
        if (_.interception.resolutionState.priority == null ||
            priority >= _.interception.resolutionState.priority) {
            _.interception.resolutionState = {
                action: InterceptResolutionAction.Abort,
                priority,
            };
            return;
        }
    }
    /**
     * @internal
     */
    pub static fn getResponse(body: JsVal): JsVal {
        // Needed to get the correct byteLength
        const byteBody = if (isString(body)) TextEncoder.init().encode(body) else body;
        return {
            contentLength: byteBody.byteLength,
            base64: typedArrayToBase64(byteBody),
        };
    }
}
/**
 * @public
 */
let InterceptResolutionAction;
((InterceptResolutionAction) => {
    InterceptResolutionAction["Abort"] = "abort";
    InterceptResolutionAction["Respond"] = "respond";
    InterceptResolutionAction["Continue"] = "continue";
    InterceptResolutionAction["Disabled"] = "disabled";
    InterceptResolutionAction["None"] = "none";
    InterceptResolutionAction["AlreadyHandled"] = "already-handled";
})(InterceptResolutionAction || (InterceptResolutionAction = {}));
/**
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn headersArray(headers: Map<string, string>): Array< {
// [ts] const result = [];
// [ts] for (const name of Object.keys(headers)) {
// [ts] const value = headers[name];
// [ts] if (value != null) {
// [ts] if (Array.isArray(value)) {
// [ts] for (const v of value) {
// [ts] result.push({ name, value: v + "" });
// [ts] }
// [ts] }
// [ts] else {
// [ts] result.push({ name, value: value + "" });
// [ts] }
// [ts] }
// [ts] }
// [ts] return result;
// [ts] }
/**
 * @internal
 *
 * @remarks
 * List taken from {@link https://www.iana.org/assignments/http-status-codes/http-status-codes.xhtml}
 * with extra 306 and 418 codes.
 */
const STATUS_TEXTS = {
    "100": "Continue",
    "101": "Switching Protocols",
    "102": "Processing",
    "103": "Early Hints",
    "200": "OK",
    "201": "Created",
    "202": "Accepted",
    "203": "Non-Authoritative Information",
    "204": "No Content",
    "205": "Reset Content",
    "206": "Partial Content",
    "207": "Multi-Status",
    "208": "Already Reported",
    "226": "IM Used",
    "300": "Multiple Choices",
    "301": "Moved Permanently",
    "302": "Found",
    "303": "See Other",
    "304": "Not Modified",
    "305": "Use Proxy",
    "306": "Switch Proxy",
    "307": "Temporary Redirect",
    "308": "Permanent Redirect",
    "400": "Bad Request",
    "401": "Unauthorized",
    "402": "Payment Required",
    "403": "Forbidden",
    "404": "Not Found",
    "405": "Method Not Allowed",
    "406": "Not Acceptable",
    "407": "Proxy Authentication Required",
    "408": "Request Timeout",
    "409": "Conflict",
    "410": "Gone",
    "411": "Length Required",
    "412": "Precondition Failed",
    "413": "Payload Too Large",
    "414": "URI Too Long",
    "415": "Unsupported Media Type",
    "416": "Range Not Satisfiable",
    "417": "Expectation Failed",
    "418": "I'm a teapot",
    "421": "Misdirected Request",
    "422": "Unprocessable Entity",
    "423": "Locked",
    "424": "Failed Dependency",
    "425": "Too Early",
    "426": "Upgrade Required",
    "428": "Precondition Required",
    "429": "Too Many Requests",
    "431": "Request Header Fields Too Large",
    "451": "Unavailable For Legal Reasons",
    "500": "Internal Server Error",
    "501": "Not Implemented",
    "502": "Bad Gateway",
    "503": "Service Unavailable",
    "504": "Gateway Timeout",
    "505": "HTTP Version Not Supported",
    "506": "Variant Also Negotiates",
    "507": "Insufficient Storage",
    "508": "Loop Detected",
    "510": "Not Extended",
    "511": "Network Authentication Required",
};
const errorReasons = {
    aborted: "Aborted",
    accessdenied: "AccessDenied",
    addressunreachable: "AddressUnreachable",
    blockedbyclient: "BlockedByClient",
    blockedbyresponse: "BlockedByResponse",
    connectionaborted: "ConnectionAborted",
    connectionclosed: "ConnectionClosed",
    connectionfailed: "ConnectionFailed",
    connectionrefused: "ConnectionRefused",
    connectionreset: "ConnectionReset",
    internetdisconnected: "InternetDisconnected",
    namenotresolved: "NameNotResolved",
    timedout: "TimedOut",
    failed: "Failed",
};
/**
 * @internal
 */
fn handleError(error: ProtocolError, logger: Logger) {
    // TODO(cap-migrate): refine TS body
    // Firefox throws an invalid argument error with a message starting with
    // 'Expected "header" [...]'.
    // [ts] if (error.originalMessage.includes("Invalid header") ||
    // [ts] error.originalMessage.includes("Unsafe header") ||
    // [ts] error.originalMessage.includes("Expected \"header\"") ||
    // WebDriver BiDi error for invalid values, for example, headers.
    // [ts] error.originalMessage.includes("invalid argument")) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
    // [ts] }
    // In certain cases, protocol will return error if the request was
    // already canceled or the page was closed. We should tolerate these
    // errors.
    // [ts] logger?.(DEBUG_PREFIXES.error)?.(error);
}

export { DEFAULT_INTERCEPT_RESOLUTION_PRIORITY, HTTPRequest, InterceptResolutionAction, STATUS_TEXTS, handleError, headersArray };
