// Migrated from TypeScript (src/internal/operators/mergeMap.ts) via cap from -ts

import { ObservableInput, OperatorFunction, ObservedValueOf } from "../types.cp";
import { map } from "./map.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { operate } from "../util/lift.cp";
import { mergeInternals } from "./mergeInternals.cp";
import { isFunction } from "../util/isFunction.cp";

/* tslint:disable:max-line-length */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMap<T, O>(project: value: T, index: number = > O, concurrent: f64? = null): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMap<T, O>(project: value: T, index: number = > O, resultSelector: string?, concurrent: f64? = null): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMap<T, R, O>(project: value: T, index: number = > O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number = > R, concurrent: f64? = null): OperatorFunction<T, R>
// [ts] /* tslint:enable:max-line-length */

/**
 * Projects each source value to an Observable which is merged in the output
 * Observable.
 *
 * <span class="informal">Maps each value to an Observable, then flattens all of
 * these inner Observables using {@link mergeAll}.</span>
 *
 * ![](mergeMap.png)
 *
 * Returns an Observable that emits items based on applying a function that you
 * supply to each item emitted by the source Observable, where that function
 * returns an Observable, and then merging those resulting Observables and
 * emitting the results of this merger.
 *
 * ## Example
 *
 * Map and flatten each letter to an Observable ticking every 1 second
 *
 * ```ts
 * import { of, mergeMap, interval, map } from 'rxjs';
 *
 * const letters = of('a', 'b', 'c');
 * const result = letters.pipe(
 *   mergeMap(x => interval(1000).pipe(map(i => x + i)))
 * );
 *
 * result.subscribe(x => console.log(x));
 *
 * // Results in the following:
 * // a0
 * // b0
 * // c0
 * // a1
 * // b1
 * // c1
 * // continues to list a, b, c every second with respective ascending integers
 * ```
 *
 * @see {@link concatMap}
 * @see {@link exhaustMap}
 * @see {@link merge}
 * @see {@link mergeAll}
 * @see {@link mergeMapTo}
 * @see {@link mergeScan}
 * @see {@link switchMap}
 *
 * @param project A function that, when applied to an item emitted by the source
 * Observable, returns an Observable.
 * @param concurrent Maximum number of `ObservableInput`s being subscribed to concurrently.
 * @return A function that returns an Observable that emits the result of
 * applying the projection function (and the optional deprecated
 * `resultSelector`) to each item emitted by the source Observable and merging
 * the results of the Observables obtained from this transformation.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMap<T, R, O>(project: value: T, index: number = > O, resultSelector: string? = null, concurrent: f64 = Infinity): OperatorFunction<T, string> {
// [ts] if (isFunction(resultSelector)) {
// DEPRECATED PATH
// [ts] return mergeMap((a, i) => map((b, ii) => resultSelector(a, b, i, ii))(innerFrom(project(a, i))), concurrent);
// [ts] } else if (@typeName(resultSelector) == "number") {
// [ts] concurrent = resultSelector;
// [ts] }
// [ts] return operate((source, subscriber) => mergeInternals(source, subscriber, project, concurrent));
// [ts] }
