// Migrated from TypeScript (src/internal/symbol/observable.ts) via cap from -ts

/**
 * Symbol.observable or a string "@@observable". Used for interop
 *
 * @deprecated We will no longer be exporting this symbol in upcoming versions of RxJS.
 * Instead polyfill and use Symbol.observable directly *or* use https://www.npmjs.com/package/symbol-observable
 */
pub const observable = (() => (@typeName(Symbol) == "function" && "__symbol_observable") || "@@observable")();
