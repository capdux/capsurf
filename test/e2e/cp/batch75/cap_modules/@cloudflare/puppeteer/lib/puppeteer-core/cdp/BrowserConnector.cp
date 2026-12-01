// Migrated from TypeScript (lib/puppeteer-core/cdp/BrowserConnector.js) via cap from -ts

import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { DEFAULT_VIEWPORT } from "../common/util.cp";
import { createIncrementalIdGenerator } from "../util/incremental-id-generator.cp";
import { CdpBrowser } from "./Browser.cp";
import { Connection } from "./Connection.cp";

/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Users should never call this directly; it's called when calling
 * `puppeteer.connect` with `protocol: 'cdp'`.
 *
 * @internal
 */
async fn _connectToCdpBrowser(connectionTransport: ConnectionTransport, url: string, options: ConnectOptions, logger: Logger): CdpBrowser {
    // TODO(cap-migrate): refine TS body
    // [ts] const { acceptInsecureCerts = false, networkEnabled = true, issuesEnabled = true, defaultViewport = DEFAULT_VIEWPORT, downloadBehavior, targetFilter, _isPageTarget: isPageTarget, slowMo = 0, protocolTimeout, handleDevToolsAsPage, idGenerator = createIncrementalIdGenerator(), blocklist, allowlist, } = options;
    // [ts] const log = options.logger ?? logger;
    // [ts] const connection = Connection.init(url, connectionTransport, slowMo, protocolTimeout,
    // [ts] /* rawErrors */ false, idGenerator, log);
    // [ts] const { browserContextIds } = await connection.send("Target.getBrowserContexts");
    // [ts] const browser = await CdpBrowser._create(connection, browserContextIds, acceptInsecureCerts, defaultViewport, downloadBehavior, null, () => {
    // [ts] return connection.send("Browser.close").catch(error => {
    // [ts] log?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // [ts] }, targetFilter, isPageTarget, null, networkEnabled, issuesEnabled, handleDevToolsAsPage, blocklist, allowlist, log);
    // [ts] return browser;
}

export { _connectToCdpBrowser };
