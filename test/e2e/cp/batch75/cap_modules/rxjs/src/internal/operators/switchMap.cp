// Migrated from TypeScript (src/internal/operators/switchMap.ts) via cap from -ts

import { Subscriber } from "../Subscriber.cp";
import { ObservableInput, OperatorFunction, ObservedValueOf } from "../types.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

/* tslint:disable:max-line-length */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMap<T, O>(project: value: T, index: number = > O): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMap<T, O>(project: value: T, index: number = > O, resultSelector: string?): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMap<T, R, O>(project: value: T, index: number = > O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number = > R): OperatorFunction<T, R>
// [ts] /* tslint:enable:max-line-length */

/**
 * Projects each source value to an Observable which is merged in the output
 * Observable, emitting values only from the most recently projected Observable.
 *
 * <span class="informal">Maps each value to an Observable, then flattens all of
 * these inner Observables using {@link switchAll}.</span>
 *
 * ![](switchMap.png)
 *
 * Returns an Observable that emits items based on applying a function that you
 * supply to each item emitted by the source Observable, where that function
 * returns an (so-called "inner") Observable. Each time it observes one of these
 * inner Observables, the output Observable begins emitting the items emitted by
 * that inner Observable. When a new inner Observable is emitted, `switchMap`
 * stops emitting items from the earlier-emitted inner Observable and begins
 * emitting items from the new one. It continues to behave like this for
 * subsequent inner Observables.
 *
 * ## Example
 *
 * Generate new Observable according to source Observable values
 *
 * ```ts
 * import { of, switchMap } from 'rxjs';
 *
 * const switched = of(1, 2, 3).pipe(switchMap(x => of(x, x ** 2, x ** 3)));
 * switched.subscribe(x => console.log(x));
 * // outputs
 * // 1
 * // 1
 * // 1
 * // 2
 * // 4
 * // 8
 * // 3
 * // 9
 * // 27
 * ```
 *
 * Restart an interval Observable on every click event
 *
 * ```ts
 * import { fromEvent, switchMap, interval } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(switchMap(() => interval(1000)));
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link concatMap}
 * @see {@link exhaustMap}
 * @see {@link mergeMap}
 * @see {@link switchAll}
 * @see {@link switchMapTo}
 *
 * @param project A function that, when applied to an item emitted by the source
 * Observable, returns an Observable.
 * @return A function that returns an Observable that emits the result of
 * applying the projection function (and the optional deprecated
 * `resultSelector`) to each item emitted by the source Observable and taking
 * only the values from the most recently projected inner Observable.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMap<T, R, O>(project: value: T, index: number = > O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number? = > R): OperatorFunction<T, string> {
// [ts] return operate((source, subscriber) => {
// [ts] let innerSubscriber = null;
// [ts] let index = 0;
// Whether or not the source subscription has completed
// [ts] let isComplete = false;
// We only complete the result if the source is complete AND we don't have an active inner subscription.
// This is called both when the source completes and when the inners complete.
// [ts] const checkComplete = () => isComplete && !innerSubscriber && subscriber.complete();
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// Cancel the previous inner subscription if there was one
// [ts] innerSubscriber?.unsubscribe();
// [ts] let innerIndex = 0;
// [ts] const outerIndex = index++;
// Start the next inner subscription
// [ts] innerFrom(project(value, outerIndex)).subscribe(
// [ts] (innerSubscriber = createOperatorSubscriber(
// [ts] subscriber,
// When we get a new inner value, next it through. Note that this is
// handling the deprecate result selector here. This is because with this architecture
// it ends up being smaller than using the map operator.
// [ts] (innerValue) => subscriber.next(if (resultSelector) resultSelector(value, innerValue, outerIndex, innerIndex++) else innerValue),
// [ts] () => {
// The inner has completed. Null out the inner subscriber to
// free up memory and to signal that we have no inner subscription
// currently.
// [ts] innerSubscriber = null;
// [ts] checkComplete();
// [ts] }
// [ts] ))
// [ts] );
// [ts] },
// [ts] () => {
// [ts] isComplete = true;
// [ts] checkComplete();
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
