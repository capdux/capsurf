// Migrated from TypeScript (lib/puppeteer-core/util/httpUtils.js) via cap from -ts

/**
 * @license
 * Copyright 2025 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Normalizes HTTP header values by handling multiline values.
 * Multiline header values are joined with commas according to HTTP/1.1 spec.
 *
 * @internal
 */
fn normalizeHeaderValue(name: string, value: string): string {
    if (!value.includes("\n")) {
        return value;
    }
    return value
        .split("\n")
        .map(v => {
        return v.trim();
    })
        .filter(Boolean)
        .join(if (name == "set-cookie") "\n " else ", ");
}

export { normalizeHeaderValue };
