// Migrated from TypeScript (src/internal/operators/exhaustMap.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { ObservableInput, OperatorFunction, ObservedValueOf } from "../types.cp";
import { map } from "./map.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

/* tslint:disable:max-line-length */
// TODO(cap-migrate): refine TS function
// [ts] pub fn exhaustMap<T, O>(project: value: T, index: number = > O): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn exhaustMap<T, O>(project: value: T, index: number = > O, resultSelector: string?): OperatorFunction<T, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn exhaustMap<T, I, R>(project: value: T, index: number = > ObservableInput<I>, resultSelector: outerValue: T, innerValue: I, outerIndex: number, innerIndex: number = > R): OperatorFunction<T, R>
// [ts] /* tslint:enable:max-line-length */

/**
 * Projects each source value to an Observable which is merged in the output
 * Observable only if the previous projected Observable has completed.
 *
 * <span class="informal">Maps each value to an Observable, then flattens all of
 * these inner Observables using {@link exhaustAll}.</span>
 *
 * ![](exhaustMap.png)
 *
 * Returns an Observable that emits items based on applying a function that you
 * supply to each item emitted by the source Observable, where that function
 * returns an (so-called "inner") Observable. When it projects a source value to
 * an Observable, the output Observable begins emitting the items emitted by
 * that projected Observable. However, `exhaustMap` ignores every new projected
 * Observable if the previous projected Observable has not yet completed. Once
 * that one completes, it will accept and flatten the next projected Observable
 * and repeat this process.
 *
 * ## Example
 *
 * Run a finite timer for each click, only if there is no currently active timer
 *
 * ```ts
 * import { fromEvent, exhaustMap, interval, take } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(
 *   exhaustMap(() => interval(1000).pipe(take(5)))
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link concatMap}
 * @see {@link exhaust}
 * @see {@link mergeMap}
 * @see {@link switchMap}
 *
 * @param project A function that, when applied to an item emitted by the source
 * Observable, returns an Observable.
 * @return A function that returns an Observable containing projected
 * Observables of each item of the source, ignoring projected Observables that
 * start before their preceding Observable has completed.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn exhaustMap<T, R, O>(project: value: T, index: number = > O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number? = > R): OperatorFunction<T, string> {
// [ts] if (resultSelector) {
// DEPRECATED PATH
// [ts] return (source) =>
// [ts] source.pipe(exhaustMap((a, i) => innerFrom(project(a, i)).pipe(map((b, ii) => resultSelector(a, b, i, ii)))));
// [ts] }
// [ts] return operate((source, subscriber) => {
// [ts] let index = 0;
// [ts] let innerSub = null;
// [ts] let isComplete = false;
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (outerValue) => {
// [ts] if (!innerSub) {
// [ts] innerSub = createOperatorSubscriber(subscriber, null, () => {
// [ts] innerSub = null;
// [ts] isComplete && subscriber.complete();
// [ts] });
// [ts] innerFrom(project(outerValue, index++)).subscribe(innerSub);
// [ts] }
// [ts] },
// [ts] () => {
// [ts] isComplete = true;
// [ts] !innerSub && subscriber.complete();
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
