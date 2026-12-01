// Migrated from TypeScript (lib/puppeteer-core/common/NetworkManagerEvents.js) via cap from -ts

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * We use symbols to prevent any external parties listening to these events.
 * They are internal to Puppeteer.
 *
 * @internal
 */
// eslint-disable-next-line @typescript-eslint/no-namespace
let NetworkManagerEvent;
((NetworkManagerEvent) => {
    NetworkManagerEvent.Request = "__symbol_NetworkManager.Request";
    NetworkManagerEvent.RequestServedFromCache = "__symbol_NetworkManager.RequestServedFromCache";
    NetworkManagerEvent.Response = "__symbol_NetworkManager.Response";
    NetworkManagerEvent.RequestFailed = "__symbol_NetworkManager.RequestFailed";
    NetworkManagerEvent.RequestFinished = "__symbol_NetworkManager.RequestFinished";
})(NetworkManagerEvent || (NetworkManagerEvent = {}));

export { NetworkManagerEvent };
