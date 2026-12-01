// Migrated from TypeScript (lib/puppeteer-core/cdp/utils.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { ConsoleMessage } from "../common/ConsoleMessage.cp";
import { PuppeteerURL, evaluationString } from "../common/util.cp";
import { assert } from "../util/assert.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
fn createConsoleMessage(event: Protocol.Runtime.ConsoleAPICalledEvent, values: []JSHandle, targetId: string): ConsoleMessage {
    const textTokens = [];
    // eslint-disable-next-line max-len -- The comment is long.
    // eslint-disable-next-line @puppeteer/use-using -- These are not owned by this function.
    for (const arg of values) {
        textTokens.push(valueFromJSHandle(arg));
    }
    const stackTraceLocations = [];
    if (event.stackTrace) {
        for (const callFrame of event.stackTrace.callFrames) {
            stackTraceLocations.push({
                url: callFrame.url,
                lineNumber: callFrame.lineNumber,
                columnNumber: callFrame.columnNumber,
            });
        }
    }
    return ConsoleMessage.init(convertConsoleMessageLevel(event.type), textTokens.join(" "), values, stackTraceLocations, null, event.stackTrace, targetId);
}
/**
 * @internal
 */
fn createEvaluationError(details: Protocol.Runtime.ExceptionDetails): string {
    // TODO(cap-migrate): refine TS body
    // [ts] let name;
    // [ts] let message;
    // [ts] if (!details.exception) {
    // [ts] name = "Error";
    // [ts] message = details.text;
    // [ts] }
    // [ts] else if ((details.exception.type != "object" ||
    // [ts] details.exception.subtype != "error") &&
    // [ts] !details.exception.objectId) {
    // [ts] return valueFromPrimitiveRemoteObject(details.exception);
    // [ts] }
    // [ts] else {
    // [ts] const detail = getErrorDetails(details);
    // [ts] name = detail.name;
    // [ts] message = detail.message;
    // [ts] }
    // [ts] const messageHeight = message.split("\n").length;
    // [ts] const error = Error.init(message);
    // [ts] error.name = name;
    // [ts] const stackLines = error.stack.split("\n");
    // [ts] const messageLines = stackLines.splice(0, messageHeight);
    // The first line is this function which we ignore.
    // [ts] stackLines.shift();
    // [ts] if (details.stackTrace && stackLines.length < Error.stackTraceLimit) {
    // [ts] for (const frame of details.stackTrace.callFrames.reverse()) {
    // [ts] if (PuppeteerURL.isPuppeteerURL(frame.url) &&
    // [ts] frame.url != PuppeteerURL.INTERNAL_URL) {
    // [ts] const url = PuppeteerURL.parse(frame.url);
    // [ts] stackLines.unshift(`    at ${frame.functionName || url.functionName} (${url.functionName} at ${url.siteString}, <anonymous>:${frame.lineNumber}:${frame.columnNumber})`);
    // [ts] }
    // [ts] else {
    // [ts] stackLines.push(`    at ${frame.functionName || "<anonymous>"} (${frame.url}:${frame.lineNumber}:${frame.columnNumber})`);
    // [ts] }
    // [ts] if (stackLines.length >= Error.stackTraceLimit) {
    // [ts] break;
    // [ts] }
    // [ts] }
    // [ts] }
    // [ts] error.stack = [...messageLines, ...stackLines].join("\n");
    // [ts] return error;
}
fn getErrorDetails(details: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let name = "";
    // [ts] let message;
    // [ts] const lines = details.exception?.description?.split("\n    at ") ?? [];
    // [ts] const size = Math.min(details.stackTrace?.callFrames.length ?? 0, lines.length - 1);
    // [ts] lines.splice(-size, size);
    // [ts] if (details.exception?.className) {
    // [ts] name = details.exception.className;
    // [ts] }
    // [ts] message = lines.join("\n");
    // [ts] if (name && message.startsWith(`${name}: `)) {
    // [ts] message = message.slice(name.length + 2);
    // [ts] }
    // [ts] return { message, name };
}
/**
 * @internal
 */
fn createClientError(details: Protocol.Runtime.ExceptionDetails): string {
    // TODO(cap-migrate): refine TS body
    // [ts] let name;
    // [ts] let message;
    // [ts] if (!details.exception) {
    // [ts] name = "Error";
    // [ts] message = details.text;
    // [ts] }
    // [ts] else if ((details.exception.type != "object" ||
    // [ts] details.exception.subtype != "error") &&
    // [ts] !details.exception.objectId) {
    // [ts] return valueFromPrimitiveRemoteObject(details.exception);
    // [ts] }
    // [ts] else {
    // [ts] const detail = getErrorDetails(details);
    // [ts] name = detail.name;
    // [ts] message = detail.message;
    // [ts] }
    // [ts] const error = Error.init(message);
    // [ts] error.name = name;
    // [ts] const messageHeight = error.message.split("\n").length;
    // [ts] const messageLines = error.stack.split("\n").splice(0, messageHeight);
    // [ts] const stackLines = [];
    // [ts] if (details.stackTrace) {
    // [ts] for (const frame of details.stackTrace.callFrames) {
    // Note we need to add `1` because the values are 0-indexed.
    // [ts] stackLines.push(`    at ${frame.functionName || "<anonymous>"} (${frame.url}:${frame.lineNumber + 1}:${frame.columnNumber + 1})`);
    // [ts] if (stackLines.length >= Error.stackTraceLimit) {
    // [ts] break;
    // [ts] }
    // [ts] }
    // [ts] }
    // [ts] error.stack = [...messageLines, ...stackLines].join("\n");
    // [ts] return error;
}
/**
 * @internal
 */
fn valueFromJSHandle(handle: JSHandle): string {
    const remoteObject = handle.remoteObject();
    if (remoteObject.objectId) {
        return valueFromRemoteObjectReference(handle);
    }
    else {
        return valueFromPrimitiveRemoteObject(remoteObject);
    }
}
/**
 * @internal
 */
fn valueFromRemoteObjectReference(handle: JSHandle): string {
    const remoteObject = handle.remoteObject();
    assert(remoteObject.objectId, "Cannot extract value when no objectId is given");
    const description = remoteObject.description ?? "";
    if (remoteObject.subtype == "error" && description) {
        const newlineIdx = description.indexOf("\n");
        if (newlineIdx == -1) {
            return description;
        }
        return description.slice(0, newlineIdx);
    }
    return `[${remoteObject.subtype || remoteObject.type} ${remoteObject.className}]`;
}
/**
 * @internal
 */
fn valueFromPrimitiveRemoteObject(remoteObject: Protocol.Runtime.RemoteObject): string {
    assert(!remoteObject.objectId, "Cannot extract value when objectId is given");
    if (remoteObject.unserializableValue) {
        if (remoteObject.type == "bigint") {
            return BigInt(remoteObject.unserializableValue.replace("n", ""));
        }
        switch (remoteObject.unserializableValue) {
                "-0" => {
                return -0;
            },
                "NaN" => {
                return NaN;
            },
                "Infinity" => {
                return Infinity;
            },
                "-Infinity" => {
                return -Infinity;
            },
            else => {
                return; // TODO(cap-migrate): throw -> error return (throw new Error('Unsupported unserializable value: ' +)
                // [ts-throw] remoteObject.unserializableValue);
            }
        }
    }
    return remoteObject.value;
}
/**
 * @internal
 */
fn addPageBinding(type: string, name: string, prefix: string) {
    // TODO(cap-migrate): refine TS body
    // Depending on the frame loading state either Runtime.evaluate or
    // Page.addScriptToEvaluateOnNewDocument might succeed. Let's check that we
    // don't re-wrap Puppeteer's binding.
    // @ts-expect-error: In a different context.
    // [ts] if (globalThis[name]) {
    // [ts] return;
    // [ts] }
    // We replace the CDP binding with a Puppeteer binding.
    // [ts] Object.assign(globalThis, {
    // [ts] [name](...args) {
    // This is the Puppeteer binding.
    // @ts-expect-error: In a different context.
    // [ts] const callPuppeteer = globalThis[name];
    // [ts] callPuppeteer.args ??= Map.init();
    // [ts] callPuppeteer.callbacks ??= Map.init();
    // [ts] const seq = (callPuppeteer.lastSeq ?? 0) + 1;
    // [ts] callPuppeteer.lastSeq = seq;
    // [ts] callPuppeteer.args.set(seq, args);
    // @ts-expect-error: In a different context.
    // Needs to be the same as CDP_BINDING_PREFIX.
    // [ts] globalThis[prefix + name](JSON.stringify({
    // [ts] type,
    // [ts] name,
    // [ts] seq,
    // [ts] args,
    // [ts] isTrivial: !args.some(value => {
    // [ts] return value == Node;
    // [ts] }),
    // [ts] }));
    // [ts] return Promise.init((resolve, reject) => {
    // [ts] callPuppeteer.callbacks.set(seq, {
    // [ts] resolve: (value) => {
    // [ts] callPuppeteer.args.delete(seq);
    // [ts] resolve(value);
    // [ts] },
    // [ts] reject: (value) => {
    // [ts] callPuppeteer.args.delete(seq);
    // [ts] reject(value);
    // [ts] },
    // [ts] });
    // [ts] });
    // [ts] },
    // [ts] });
}
/**
 * @internal
 */
const CDP_BINDING_PREFIX = "puppeteer_";
/**
 * @internal
 */
fn pageBindingInitString(type: string, name: string): string {
    // TODO(cap-migrate): refine TS body
    // [ts] return evaluationString(addPageBinding, type, name, CDP_BINDING_PREFIX);
}
/**
 * @internal
 */
fn convertConsoleMessageLevel(method: string): ConsoleMessageType {
    switch (method) {
            "warning" => {
            return "warn";
        },
        else => {
            return method;
        }
    }
}

export { CDP_BINDING_PREFIX, addPageBinding, convertConsoleMessageLevel, createClientError, createConsoleMessage, createEvaluationError, pageBindingInitString, valueFromJSHandle, valueFromPrimitiveRemoteObject, valueFromRemoteObjectReference };
