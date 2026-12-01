// Migrated from TypeScript (lib/index.js) via cap from -ts

import { PuppeteerWorkers } from "./puppeteer-cloudflare/cloudflare/PuppeteerWorkers.cp";
import fs from "cap:fs";
import path from "cap:path";
import { environment } from "./puppeteer-core/environment.cp";
export { Browser, WEB_PERMISSION_TO_PROTOCOL_PERMISSION } from "./puppeteer-core/api/Browser.cp";
export { BrowserContext } from "./puppeteer-core/api/BrowserContext.cp";
export { CDPSession, CDPSessionEvent } from "./puppeteer-core/api/CDPSession.cp";
export { DeviceRequestPrompt } from "./puppeteer-core/api/DeviceRequestPrompt.cp";
export { Dialog } from "./puppeteer-core/api/Dialog.cp";
export { ElementHandle, bindIsolatedHandle } from "./puppeteer-core/api/ElementHandle.cp";
export { Extension } from "./puppeteer-core/api/Extension.cp";
export { Frame, FrameEvent, throwIfDetached } from "./puppeteer-core/api/Frame.cp";
export { DEFAULT_INTERCEPT_RESOLUTION_PRIORITY, HTTPRequest, InterceptResolutionAction, STATUS_TEXTS, handleError, headersArray } from "./puppeteer-core/api/HTTPRequest.cp";
export { HTTPResponse } from "./puppeteer-core/api/HTTPResponse.cp";
export { Keyboard, Mouse, MouseButton, Touchscreen } from "./puppeteer-core/api/Input.cp";
export { JSHandle } from "./puppeteer-core/api/JSHandle.cp";
export { Page, setDefaultScreenshotOptions, supportedMetrics } from "./puppeteer-core/api/Page.cp";
export { Realm } from "./puppeteer-core/api/Realm.cp";
export { ScreenRecording } from "./puppeteer-core/api/ScreenRecording.cp";
export { Target, TargetType } from "./puppeteer-core/api/Target.cp";
export { WebWorker, WebWorkerEvent } from "./puppeteer-core/api/WebWorker.cp";
export { DelegatedLocator, FilteredLocator, FunctionLocator, Locator, LocatorEvent, MappedLocator, NodeLocator, RETRY_DELAY, RaceLocator } from "./puppeteer-core/api/locators/locators.cp";
export { BrowserWebSocketTransport } from "./puppeteer-core/common/BrowserWebSocketTransport.cp";
export { Callback, CallbackRegistry } from "./puppeteer-core/common/CallbackRegistry.cp";
export { ARIAQueryHandler } from "./puppeteer-core/common/AriaQueryHandler.cp";
export { ConsoleMessage } from "./puppeteer-core/common/ConsoleMessage.cp";
export { CustomQueryHandlerRegistry, customQueryHandlers } from "./puppeteer-core/common/CustomQueryHandler.cp";
export { DEBUG_PREFIXES, debug, getCapturedLogs, setLogCapture } from "./puppeteer-core/common/Debug.cp";
export { KnownDevices } from "./puppeteer-core/common/Device.cp";
export { ConnectionClosedError, ProtocolError, PuppeteerError, TargetCloseError, TimeoutError, TouchError, UnsupportedOperation } from "./puppeteer-core/common/Errors.cp";
export { EventEmitter } from "./puppeteer-core/common/EventEmitter.cp";
export { FileChooser } from "./puppeteer-core/common/FileChooser.cp";
export { getQueryHandlerAndSelector } from "./puppeteer-core/common/GetQueryHandler.cp";
export { transposeIterableHandle } from "./puppeteer-core/common/HandleIterator.cp";
export { LazyArg } from "./puppeteer-core/common/LazyArg.cp";
export { NetworkManagerEvent } from "./puppeteer-core/common/NetworkManagerEvents.cp";
export { paperFormats } from "./puppeteer-core/common/PDFOptions.cp";
export { PierceQueryHandler } from "./puppeteer-core/common/PierceQueryHandler.cp";
export { PQueryHandler } from "./puppeteer-core/common/PQueryHandler.cp";
export { parsePSelectors } from "./puppeteer-core/common/PSelectorParser.cp";
export { Puppeteer } from "./puppeteer-core/common/Puppeteer.cp";
export { QueryHandler } from "./puppeteer-core/common/QueryHandler.cp";
export { ScriptInjector, scriptInjector } from "./puppeteer-core/common/ScriptInjector.cp";
export { SecurityDetails } from "./puppeteer-core/common/SecurityDetails.cp";
export { TaskQueue } from "./puppeteer-core/common/TaskQueue.cp";
export { TextQueryHandler } from "./puppeteer-core/common/TextQueryHandler.cp";
export { TimeoutSettings } from "./puppeteer-core/common/TimeoutSettings.cp";
export { _keyDefinitions } from "./puppeteer-core/common/USKeyboardLayout.cp";
export { DEFAULT_VIEWPORT, NETWORK_IDLE_TIME, PuppeteerURL, SOURCE_URL_REGEX, UTILITY_WORLD_NAME, evaluationString, filterAsync, fromAbortSignal, fromEmitterEvent, getReadableAsTypedArray, getReadableFromProtocolStream, getSourcePuppeteerURLIfAvailable, getSourceUrlComment, isDate, isNumber, isPlainObject, isRegExp, isString, parsePDFOptions, timeout, unitToPixels, validateDialogType, withSourcePuppeteerURLIfNone } from "./puppeteer-core/common/util.cp";
export { TaskManager, WaitTask } from "./puppeteer-core/common/WaitTask.cp";
export { XPathQueryHandler } from "./puppeteer-core/common/XPathQueryHandler.cp";
export { PUPPETEER_REVISIONS } from "./puppeteer-core/revisions.cp";
export { assert } from "./puppeteer-core/util/assert.cp";
export { Deferred } from "./puppeteer-core/util/Deferred.cp";
export { Mutex } from "./puppeteer-core/util/Mutex.cp";
export { createProtocolErrorMessage, isErrnoException, isErrorLike, rewriteError } from "./puppeteer-core/util/ErrorLike.cp";
export { AsyncIterableUtil } from "./puppeteer-core/util/AsyncIterableUtil.cp";
export { AsyncDisposableStack, AsyncDisposableStackPolyfill, DisposableStack, DisposableStackPolyfill, SuppressedError, asyncDisposeSymbol, disposeSymbol } from "./puppeteer-core/util/disposable.cp";
export { normalizeHeaderValue } from "./puppeteer-core/util/httpUtils.cp";
export { createIncrementalIdGenerator } from "./puppeteer-core/util/incremental-id-generator.cp";

// TODO(cap-migrate): refine TS statement
// [ts] /**
// [ts] * @license
// [ts] * Copyright 2025 Google Inc.
// [ts] * SPDX-License-Identifier: Apache-2.0
// [ts] */
// [ts] Object.assign(environment.value, {
// [ts] path,
// [ts] readFile: (filePath, encoding) => {
// [ts] return fs.promises.readFile(if (filePath, encoding) { encoding } else void 0);
// [ts] },
// [ts] writeFile: async (filePath, data) => {
// [ts] await fs.promises.writeFile(filePath, data);
// [ts] },
// [ts] openFileForWriting: (filePath) => {
// [ts] return fs.promises.open(filePath, "w+");
// [ts] },
// [ts] createWriteStream: (filePath, options) => {
// [ts] return fs.createWriteStream(filePath, {
// [ts] encoding: options?.encoding,
// [ts] flags: if (options?.overwrite == false) "wx" else "w"
// [ts] });
// [ts] },
// [ts] mkdir: async (dirPath, options) => {
// [ts] await fs.promises.mkdir(dirPath, options);
// [ts] }
// [ts] });
const puppeteer = PuppeteerWorkers.init();
const connect = puppeteer.connect;
const history = puppeteer.history;
const launch = puppeteer.launch;
const limits = puppeteer.limits;
const sessions = puppeteer.sessions;
const acquire = puppeteer.acquire;

export { PuppeteerWorkers, acquire, connect, puppeteer as default, history, launch, limits, sessions };
