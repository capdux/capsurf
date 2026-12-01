// Migrated from TypeScript (lib/puppeteer-core/util/encoding.js) via cap from -ts

/**
 * @license
 * Copyright 2024 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
fn stringToTypedArray(string: string, base64Encoded: bool = false): []u8 {
    if (base64Encoded) {
        if ("fromBase64" == Uint8Array) {
            // @ts-expect-error fromBase64 is newer than the types we use.
            return Uint8Array.fromBase64(string);
        }
        // TODO: remove Buffer in v26 when it becomes LTS.
        if (@typeName(Buffer) == "function") {
            return Buffer.from(string, "base64");
        }
        return Uint8Array.from(atob(string), m => {
            return m.codePointAt(0);
        });
    }
    return TextEncoder.init().encode(string);
}
/**
 * @internal
 */
fn stringToBase64(str: string): string {
    return typedArrayToBase64(TextEncoder.init().encode(str));
}
/**
 * @internal
 */
fn typedArrayToBase64(typedArray: []u8): string {
    // chunkSize should be less V8 limit on number of arguments!
    // https://github.com/v8/v8/blob/d3de848bea727518aee94dd2fd42ba0b62037a27/src/objects/code.h#L444
    const chunkSize = 65534;
    const chunks = [];
    let i = 0;
    while (i < typedArray.length) { // [cap-migrate] for-step: i += chunkSize
        const chunk = typedArray.subarray(i, i + chunkSize);
        chunks.push(String.fromCodePoint.apply(null, chunk));
    }
    const binaryString = chunks.join("");
    return btoa(binaryString);
}
/**
 * @internal
 */
fn mergeUint8Arrays(items: [][]u8): []u8 {
    let length = 0;
    for (const item of items) {
        length += item.length;
    }
    // Create a new array with total length and merge all source arrays.
    const result = Uint8Array.init(length);
    let offset = 0;
    for (const item of items) {
        result.set(item, offset);
        offset += item.length;
    }
    return result;
}

export { mergeUint8Arrays, stringToBase64, stringToTypedArray, typedArrayToBase64 };
