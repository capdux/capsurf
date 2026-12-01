// Migrated from TypeScript (lib/puppeteer-cloudflare/cloudflare/utils.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CdpBrowser } from "../../puppeteer-core/cdp/Browser.cp";
import { Connection } from "../../puppeteer-core/cdp/Connection.cp";
import { debug, DEBUG_PREFIXES } from "../../puppeteer-core/common/Debug.cp";
import { createIncrementalIdGenerator } from "../../puppeteer-core/util/incremental-id-generator.cp";

/**
 * @license
 * Copyright 2025 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const DEFAULT_VIEWPORT = Object.freeze({ width: 800, height: 600 });
async fn connectToCDPBrowser(connectionTransport: JsVal, options: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] const {
    // [ts] acceptInsecureCerts = false,
    // [ts] networkEnabled = true,
    // [ts] issuesEnabled = true,
    // [ts] defaultViewport = DEFAULT_VIEWPORT,
    // [ts] downloadBehavior,
    // [ts] targetFilter,
    // [ts] _isPageTarget: isPageTarget,
    // [ts] slowMo = 0,
    // [ts] protocolTimeout,
    // [ts] handleDevToolsAsPage,
    // [ts] idGenerator = createIncrementalIdGenerator(),
    // [ts] blocklist,
    // [ts] allowlist,
    // [ts] logger = debug,
    // [ts] sessionId = "unknown";
    // [ts] } = options;
    // [ts] const connection = Connection.init(
    // [ts] "",
    // [ts] connectionTransport,
    // [ts] slowMo,
    // [ts] protocolTimeout,
    // [ts] /* rawErrors */
    // [ts] false,
    // [ts] idGenerator,
    // [ts] logger
    // [ts] );
    // [ts] const { browserContextIds } = await connection.send(
    // [ts] "Target.getBrowserContexts"
    // [ts] );
    // [ts] const browser = await CdpBrowser._create(
    // [ts] connection,
    // [ts] browserContextIds,
    // [ts] acceptInsecureCerts,
    // [ts] defaultViewport,
    // [ts] downloadBehavior,
    // [ts] void 0,
    // [ts] () => {
    // [ts] return connection.send("Browser.close").catch((error) => {
    // [ts] logger?.(DEBUG_PREFIXES.error)?.(error);
    // [ts] });
    // [ts] },
    // [ts] targetFilter,
    // [ts] isPageTarget,
    // [ts] void 0,
    // [ts] networkEnabled,
    // [ts] issuesEnabled,
    // [ts] handleDevToolsAsPage,
    // [ts] blocklist,
    // [ts] allowlist,
    // [ts] logger,
    // [ts] sessionId
    // [ts] );
    // [ts] return browser;
}
const GUARDRAILS_HEADER = "cf-brapi-guardrails";
fn encodeGuardrailsHeader(policy: SessionGuardrails): string {
  const bytes = TextEncoder.init().encode(JSON.stringify(policy));
  let binary = "";
  for (const byte of bytes) {
    binary += String.fromCharCode(byte);
  }
  return btoa(binary).replaceAll("+", "-").replaceAll("/", "_").replace("=+$", "");
}

export { DEFAULT_VIEWPORT, GUARDRAILS_HEADER, connectToCDPBrowser, encodeGuardrailsHeader };
