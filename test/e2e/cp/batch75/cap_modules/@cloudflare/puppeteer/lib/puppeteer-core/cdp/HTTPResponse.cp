// Migrated from TypeScript (lib/puppeteer-core/cdp/HTTPResponse.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { HTTPResponse } from "../api/HTTPResponse.cp";
import { ProtocolError } from "../common/Errors.cp";
import { SecurityDetails } from "../common/SecurityDetails.cp";
import { Deferred } from "../util/Deferred.cp";
import { stringToTypedArray } from "../util/encoding.cp";
import { normalizeHeaderValue } from "../util/httpUtils.cp";

/**
 * @internal
 */
class CdpHTTPResponse extends HTTPResponse {
    _priv_request: string = "";
    _priv_contentPromise: string = null;
    _priv_bodyLoadedDeferred: string = Deferred.create();
    _priv_remoteAddress: string = "";
    _priv_status: string = "";
    _priv_statusText: string = "";
    _priv_fromDiskCache: string = "";
    _priv_fromServiceWorker: string = "";
    _priv_headers: string = {};
    _priv_securityDetails: string = "";
    _priv_timing: string = "";
    pub static fn init(request: JsVal, responsePayload: JsVal, extraInfo: JsVal): CdpHTTPResponse {
        let self_val: CdpHTTPResponse = CdpHTTPResponse{};
        // [cap-migrate] super();
        self_val._priv_request = request;
        self_val._priv_remoteAddress = {
            ip: responsePayload.remoteIPAddress,
            port: responsePayload.remotePort,
        };
        self_val._priv_statusText =
            self_val._priv_parseStatusTextFromExtraInfo(extraInfo) ||
                responsePayload.statusText;
        self_val._priv_fromDiskCache = !!responsePayload.fromDiskCache;
        self_val._priv_fromServiceWorker = !!responsePayload.fromServiceWorker;
        self_val._priv_status = if (extraInfo) extraInfo.statusCode else responsePayload.status;
        const headers = if (extraInfo) extraInfo.headers else responsePayload.headers;
        for (const [key, value] of Object.entries(headers)) {
            const headerName = key.toLowerCase();
            // See https://www.rfc-editor.org/rfc/rfc9110.html#name-field-order for
            // the set-cookie exception.
            self_val._priv_headers[headerName] = normalizeHeaderValue(headerName, value);
        }
        self_val._priv_securityDetails = if (responsePayload.securityDetails) SecurityDetails.init(responsePayload.securityDetails) else null;
        self_val._priv_timing = responsePayload.timing || null;
        return self_val;
    }
    fn _priv_parseStatusTextFromExtraInfo(extraInfo: auto) {
        if (!extraInfo || !extraInfo.headersText) {
            return;
        }
        const firstLine = extraInfo.headersText.split("\r", 1)[0];
        if (!firstLine || firstLine.length > 1_000) {
            return;
        }
        const match_val = firstLine.match("[^ ]* [^ ]* (.*)");
        if (!match_val) {
            return;
        }
        const statusText = match_val[1];
        if (!statusText) {
            return;
        }
        return statusText;
    }
    pub fn _resolveBody(err: JsVal): JsVal {
        if (err) {
            return _._priv_bodyLoadedDeferred.reject(err);
        }
        return _._priv_bodyLoadedDeferred.resolve();
    }
    pub fn remoteAddress(): JsVal {
        return _._priv_remoteAddress;
    }
    pub fn url(): JsVal {
        return _._priv_request.url();
    }
    pub fn status(): JsVal {
        return _._priv_status;
    }
    pub fn statusText(): JsVal {
        return _._priv_statusText;
    }
    pub fn headers(): JsVal {
        return _._priv_headers;
    }
    pub fn securityDetails(): JsVal {
        return _._priv_securityDetails;
    }
    pub fn timing(): JsVal {
        return _._priv_timing;
    }
    pub fn content(*_): JsVal {
        if (!_._priv_contentPromise) {
            _._priv_contentPromise = _._priv_bodyLoadedDeferred
                .valueOrThrow()
                .then(async () => {
                { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                    // Use CDPSession from corresponding request to retrieve body, as it's client
                    // might have been updated (e.g. for an adopted OOPIF).
                    const response = await _._priv_request.client.send("Network.getResponseBody", {
                        requestId: _._priv_request.id,
                    });
                    return stringToTypedArray(response.body, response.base64Encoded);
                }
                { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
                    if (error == ProtocolError &&
                        error.originalMessage ==
                            "No resource with given identifier found") {
                        return; // TODO(cap-migrate): throw -> error return (throw new ProtocolError('Could not load response body for this request. This might happen if the request is a preflight request.');)
                    }
                    return; // TODO(cap-migrate): throw -> error return (throw error;)
                }
            });
        }
        return _._priv_contentPromise;
    }
    pub fn request(): JsVal {
        return _._priv_request;
    }
    pub fn fromCache(): bool {
        return _._priv_fromDiskCache || _._priv_request._fromMemoryCache;
    }
    pub fn fromServiceWorker(): JsVal {
        return _._priv_fromServiceWorker;
    }
    pub fn frame(): JsVal {
        return _._priv_request.frame();
    }
}

export { CdpHTTPResponse };
