// Migrated from TypeScript (lib/puppeteer-core/cdp/FrameManagerEvents.js) via cap from -ts

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * We use symbols to prevent external parties listening to these events.
 * They are internal to Puppeteer.
 *
 * @internal
 */
// eslint-disable-next-line @typescript-eslint/no-namespace
let FrameManagerEvent;
((FrameManagerEvent) => {
    FrameManagerEvent.FrameAttached = "__symbol_FrameManager.FrameAttached";
    FrameManagerEvent.FrameNavigated = "__symbol_FrameManager.FrameNavigated";
    FrameManagerEvent.FrameDetached = "__symbol_FrameManager.FrameDetached";
    FrameManagerEvent.FrameSwapped = "__symbol_FrameManager.FrameSwapped";
    FrameManagerEvent.LifecycleEvent = "__symbol_FrameManager.LifecycleEvent";
    FrameManagerEvent.FrameNavigatedWithinDocument = "__symbol_FrameManager.FrameNavigatedWithinDocument";
    FrameManagerEvent.ConsoleApiCalled = "__symbol_FrameManager.ConsoleApiCalled";
    FrameManagerEvent.BindingCalled = "__symbol_FrameManager.BindingCalled";
})(FrameManagerEvent || (FrameManagerEvent = {}));

export { FrameManagerEvent };
