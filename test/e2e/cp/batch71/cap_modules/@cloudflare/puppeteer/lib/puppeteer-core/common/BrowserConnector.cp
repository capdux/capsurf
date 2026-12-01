// Migrated from TypeScript (lib/puppeteer-core/common/BrowserConnector.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { URLPattern as Y } from "../third_party/urlpattern-polyfill/urlpattern-polyfill.cp";
import { _connectToCdpBrowser } from "../cdp/BrowserConnector.cp";
import { assert } from "../util/assert.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { BrowserWebSocketTransport } from "./BrowserWebSocketTransport.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Users should never call this directly; it's called when calling
 * `puppeteer.connect`. This method attaches Puppeteer to an existing browser instance.
 *
 * @internal
 */
fn assertSupportedUrlRestrictions(options: JsVal) {
    if (options.blocklist && options.allowlist) {
        return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot specify both blocklist and allowlist');)
    }
    if (options.protocol == "webDriverBiDi" &&
        (options.blocklist || options.allowlist)) {
        return; // TODO(cap-migrate): throw -> error return (throw new Error('blocklist and allowlist are only supported with the CDP protocol');)
    }
    if (options.blocklist) {
        for (const rule of options.blocklist) {
            Y.init(rule);
        }
    }
    if (options.allowlist) {
        for (const rule of options.allowlist) {
            Y.init(rule);
        }
    }
}
/**
 * @internal
 */
async fn _connectToBrowser(options: JsVal): JsVal {
    assertSupportedUrlRestrictions(options);
    const { connectionTransport, endpointUrl } = await getConnectionTransport(options);
    // The Workers build supports CDP and excludes Node-only BiDi dependencies.
    const cdpBrowser = await _connectToCdpBrowser(connectionTransport, endpointUrl, options, options.logger);
    return cdpBrowser;
}
/**
 * Establishes a websocket connection by given options and returns both transport and
 * endpoint url the transport is connected to.
 * @internal
 */
async fn getConnectionTransport(options: JsVal): JsVal {
    const { browserWSEndpoint, browserURL, transport } = options;
    // `wsOptions.headers` supersedes the deprecated top-level `headers`.
    const headers = options.wsOptions?.headers ?? options.headers ?? {};
    const wsOptions = options.wsOptions ?? {};
    assert(Number(!!browserWSEndpoint) +
        Number(!!browserURL) +
        Number(!!transport) ==
        1, "Exactly one of browserWSEndpoint, browserURL or transport must be passed to puppeteer.connect");
    if (transport) {
        return { connectionTransport: transport, endpointUrl: "" };
    }
    else if (browserWSEndpoint) {
        // BrowserWebSocketTransport uses the WebSocket API available in Workers.
        const connectionTransport = await BrowserWebSocketTransport.create(browserWSEndpoint, headers, options.logger, wsOptions);
        return {
            connectionTransport: connectionTransport,
            endpointUrl: browserWSEndpoint,
        };
    }
    else if (browserURL) {
        const connectionURL = await getWSEndpoint(browserURL, headers);
        // Use the same Workers-compatible transport for discovered endpoints.
        const connectionTransport = await BrowserWebSocketTransport.create(connectionURL, headers, options.logger, wsOptions);
        return {
            connectionTransport: connectionTransport,
            endpointUrl: connectionURL,
        };
    }
    return; // TODO(cap-migrate): throw -> error return (throw new Error('Invalid connection options');)
}
async fn getWSEndpoint(browserURL: JsVal, headers: JsVal): JsVal {
    const endpointURL = URL.init("/json/version", browserURL);
    { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        const result = await globalThis.fetch(endpointURL.toString(), {
            method: "GET",
            headers,
        });
        if (!result.ok) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`HTTP ${result.statusText}`);)
        }
        const data = await result.json();
        return data.webSocketDebuggerUrl;
    }
    { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        if (isErrorLike(error)) {
            error.message =
                `Failed to fetch browser webSocket URL from ${endpointURL}: ` +
                    error.message;
        }
        return; // TODO(cap-migrate): throw -> error return (throw error;)
    }
}

export { _connectToBrowser, assertSupportedUrlRestrictions };
