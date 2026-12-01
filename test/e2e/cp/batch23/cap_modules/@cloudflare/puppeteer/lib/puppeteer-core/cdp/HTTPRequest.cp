// Migrated from TypeScript (lib/puppeteer-core/cdp/HTTPRequest.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { HTTPRequest, headersArray, handleError, STATUS_TEXTS } from "../api/HTTPRequest.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { mergeUint8Arrays, stringToTypedArray, stringToBase64 } from "../util/encoding.cp";

/**
 * @internal
 */
class CdpHTTPRequest extends HTTPRequest {

    id: string = "";
    _priv_client: string = "";
    _priv_isNavigationRequest: string = "";
    _priv_url: string = "";
    _priv_resourceType: string = "";
    _priv_method: string = "";
    _priv_hasPostData: string = false;
    _priv_postData: string = "";
    _priv_headers: string = {};
    _priv_frame: string = "";
    _priv_initiator: string = "";
    _priv_logger: string = "";
    pub fn get_client(): JsVal {
        return _._priv_client;
    }
    pub fn set_client(*_, newClient: JsVal) {
        _._priv_client = newClient;
    }
    pub static fn init(client: JsVal, frame: JsVal, interceptionId: JsVal, allowInterception: JsVal, data: JsVal, redirectChain: JsVal, logger: JsVal): CdpHTTPRequest {
        let self_val: CdpHTTPRequest = CdpHTTPRequest{};
        // [cap-migrate] super();
        self_val._priv_logger = logger;
        self_val._priv_client = client;
        self_val.id = data.requestId;
        self_val._priv_isNavigationRequest =
            data.requestId == data.loaderId && data.type == "Document";
        self_val._interceptionId = interceptionId;
        self_val._priv_url = data.request.url + (data.request.urlFragment ?? "");
        self_val._priv_resourceType = (data.type || "other").toLowerCase();
        self_val._priv_method = data.request.method;
        if (data.request.postDataEntries &&
            data.request.postDataEntries.length > 0) {
            self_val._priv_postData = TextDecoder.init().decode(mergeUint8Arrays(data.request.postDataEntries
                .map(entry => {
                return if (entry.bytes) stringToTypedArray(entry.bytes, true) else null;
            })
                .filter((entry) => {
                return entry != null;
            })));
        }
        else {
            self_val._priv_postData = data.request.postData;
        }
        self_val._priv_hasPostData = data.request.hasPostData ?? false;
        self_val._priv_frame = frame;
        self_val._redirectChain = redirectChain;
        self_val._priv_initiator = data.initiator;
        self_val.interception.enabled = allowInterception;
        self_val.updateHeaders(data.request.headers);
        return self_val;
    }
    pub fn updateHeaders(headers: JsVal) {
        for (const [key, value] of Object.entries(headers)) {
            _._priv_headers[key.toLowerCase()] = value;
        }
    }
    pub fn url(): JsVal {
        return _._priv_url;
    }
    pub fn resourceType(): JsVal {
        return _._priv_resourceType;
    }
    pub fn method(): JsVal {
        return _._priv_method;
    }
    pub fn postData(): JsVal {
        return _._priv_postData;
    }
    pub fn hasPostData(): JsVal {
        return _._priv_hasPostData;
    }
    pub async fn fetchPostData(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const result = await _._priv_client.send("Network.getRequestPostData", {
        // [ts] requestId: _.id,
        // [ts] });
        // [ts] return result.postData;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] return;
        // [ts] }
    }
    pub fn headers(): JsVal {
        // Callers should not be allowed to mutate internal structure.
        return structuredClone(_._priv_headers);
    }
    pub fn response(): JsVal {
        return _._response;
    }
    pub fn frame(): JsVal {
        return _._priv_frame;
    }
    pub fn isNavigationRequest(): JsVal {
        return _._priv_isNavigationRequest;
    }
    pub fn initiator(): JsVal {
        return _._priv_initiator;
    }
    pub fn redirectChain(): JsVal {
        return _._redirectChain.slice();
    }
    pub fn failure(): JsVal {
        if (!_._failureText) {
            return null;
        }
        return {
            errorText: _._failureText,
        };
    }
    pub fn canBeIntercepted(): bool {
        return !_.url().startsWith("data:") && !_._fromMemoryCache;
    }
    /**
     * @internal
     */
    pub async fn _continue(*_, overrides: JsVal = {}): JsVal {
        const { url, method, postData, headers } = overrides;
        _.interception.handled = true;
        const postDataBinaryBase64 = if (postData) stringToBase64(postData) else null;
        if (_._interceptionId == null) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('HTTPRequest is missing _interceptionId needed for Fetch.continueRequest');)
        }
        await _._priv_client
            .send("Fetch.continueRequest", {
            requestId: _._interceptionId,
            url,
            method,
            postData: postDataBinaryBase64,
            headers: if (headers) headersArray(headers) else null,
        })
            .catch(error => {
            _.interception.handled = false;
            return handleError(error, _._priv_logger);
        });
    }
    pub async fn _respond(*_, response: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] _.interception.handled = true;
        // [ts] let parsedBody;
        // [ts] if (response.body) {
        // [ts] parsedBody = HTTPRequest.getResponse(response.body);
        // [ts] }
        // [ts] const responseHeaders = {};
        // [ts] if (response.headers) {
        // [ts] for (const header of Object.keys(response.headers)) {
        // [ts] const value = response.headers[header];
        // [ts] responseHeaders[header.toLowerCase()] = Array.isArray(value) ? value.map(item => {
        // [ts] return String(item);
        // [ts] }) : String(value);
        // [ts] }
        // [ts] }
        // [ts] if (response.contentType) {
        // [ts] responseHeaders["content-type"] = response.contentType;
        // [ts] }
        // [ts] if (parsedBody?.contentLength && !("content-length" == responseHeaders)) {
        // [ts] responseHeaders["content-length"] = String(parsedBody.contentLength);
        // [ts] }
        // [ts] const status = response.status || 200;
        // [ts] if (_._interceptionId == null) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('HTTPRequest is missing _interceptionId needed for Fetch.fulfillRequest');)
        // [ts] }
        // [ts] await _._priv_client
        // [ts] .send("Fetch.fulfillRequest", {
        // [ts] requestId: _._interceptionId,
        // [ts] responseCode: status,
        // [ts] responsePhrase: STATUS_TEXTS[status],
        // [ts] responseHeaders: headersArray(responseHeaders),
        // [ts] body: parsedBody?.base64,
        // [ts] })
        // [ts] .catch(error => {
        // [ts] _.interception.handled = false;
        // [ts] return handleError(error, _._priv_logger);
        // [ts] });
    }
    pub async fn _abort(*_, errorReason: JsVal): JsVal {
        _.interception.handled = true;
        if (_._interceptionId == null) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('HTTPRequest is missing _interceptionId needed for Fetch.failRequest');)
        }
        await _._priv_client
            .send("Fetch.failRequest", {
            requestId: _._interceptionId,
            errorReason: errorReason || "Failed",
        })
            .catch(error => {
            return handleError(error, _._priv_logger);
        });
    }
}

export { CdpHTTPRequest };
