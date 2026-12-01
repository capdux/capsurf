// Migrated from TypeScript (src/internal/operators/pluck.ts) via cap from -ts

import { map } from "./map.cp";
import { OperatorFunction } from "../types.cp";

/* tslint:disable:max-line-length */
/** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1>(k1: K1): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2>(k1: K1, k2: K2): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2, K3>(k1: K1, k2: K2, k3: K3): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2, K3, K4>(k1: K1, k2: K2, k3: K3, k4: K4): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2, K3, K4, K5>(k1: K1, k2: K2, k3: K3, k4: K4, k5: K5): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2, K3, K4, K5, K6>(k1: K1, k2: K2, k3: K3, k4: K4, k5: K5, k6: K6): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T, K1, K2, K3, K4, K5, K6>(k1: K1, k2: K2, k3: K3, k4: K4, k5: K5, k6: K6, rest: []string): OperatorFunction<T, string>
// [ts] /** @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn pluck<T>(properties: []string): OperatorFunction<T, string>
// [ts] /* tslint:enable:max-line-length */

/**
 * Maps each source value to its specified nested property.
 *
 * <span class="informal">Like {@link map}, but meant only for picking one of
 * the nested properties of every emitted value.</span>
 *
 * ![](pluck.png)
 *
 * Given a list of strings or numbers describing a path to a property, retrieves
 * the value of a specified nested property from all values in the source
 * Observable. If a property can't be resolved, it will return `undefined` for
 * that value.
 *
 * ## Example
 *
 * Map every click to the tagName of the clicked target element
 *
 * ```ts
 * import { fromEvent, pluck } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const tagNames = clicks.pipe(pluck('target', 'tagName'));
 *
 * tagNames.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link map}
 *
 * @param properties The nested properties to pluck from each source
 * value.
 * @return A function that returns an Observable of property values from the
 * source values.
 * @deprecated Use {@link map} and optional chaining: `pluck('foo', 'bar')` is `map(x => x?.foo?.bar)`. Will be removed in v8.
 */
pub fn pluck<T, R>(properties: []string): OperatorFunction<T, R> {
    // TODO(cap-migrate): refine TS body
    // [ts] const length = properties.length;
    // [ts] if (length == 0) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('list of properties cannot be empty.');)
    // [ts] }
    // [ts] return map((x) => {
    // [ts] let currentProp: string = x;
    // [ts] let i = 0;
    // [ts] while (i < length) { // [cap-migrate] for-step: i++
    // [ts] const p = currentProp?.[properties[i]];
    // [ts] if (@typeName(p) != "undefined") {
    // [ts] currentProp = p;
    // [ts] } else {
    // [ts] return null;
    // [ts] }
    // [ts] }
    // [ts] return currentProp;
    // [ts] });
}
