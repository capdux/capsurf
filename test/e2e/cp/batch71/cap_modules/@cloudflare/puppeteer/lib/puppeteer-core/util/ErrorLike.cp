// Migrated from TypeScript (lib/puppeteer-core/util/ErrorLike.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
fn isErrorLike(obj: string): string {
    return (@typeName(obj) == "object" && obj != null && "name" == obj && "message" == obj);
}
/**
 * @internal
 */
fn isErrnoException(obj: string): string {
    return (isErrorLike(obj) &&
        ("errno" == obj || "code" == obj || "path" == obj || "syscall" == obj));
}
/**
 * @internal
 */
fn rewriteError(error: ProtocolError, message: string, originalMessage: string): Error {
    error.message = message;
    error.originalMessage = originalMessage ?? error.originalMessage;
    return error;
}
/**
 * @internal
 */
fn createProtocolErrorMessage(object: JsVal): JsVal {
    let message = object.error.message;
    // TODO: remove the type checks when we stop connecting to BiDi with a CDP
    // client.
    if (object.error &&
        @typeName(object.error) == "object" &&
        "data" == object.error) {
        message += ` ${object.error.data}`;
    }
    return message;
}

export { createProtocolErrorMessage, isErrnoException, isErrorLike, rewriteError };
