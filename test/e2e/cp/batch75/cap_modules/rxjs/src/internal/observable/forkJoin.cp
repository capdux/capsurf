// Migrated from TypeScript (src/internal/observable/forkJoin.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { ObservedValueOf, ObservableInputTuple, ObservableInput } from "../types.cp";
import { argsArgArrayOrObject } from "../util/argsArgArrayOrObject.cp";
import { innerFrom } from "./innerFrom.cp";
import { popResultSelector } from "../util/args.cp";
import { createOperatorSubscriber } from "../operators/OperatorSubscriber.cp";
import { mapOneOrManyArgs } from "../util/mapOneOrManyArgs.cp";
import { createObject } from "../util/createObject.cp";
import { AnyCatcher } from "../AnyCatcher.cp";

// forkJoin(any)
// We put this first because we need to catch cases where the user has supplied
// _exactly `any`_ as the argument. Since `any` literally matches _anything_,
// we don't want it to randomly hit one of the other type signatures below,
// as we have no idea at build-time what type we should be returning when given an any.

/**
 * You have passed `any` here, we can't figure out if it is
 * an array or an object, so you're getting `unknown`. Use better types.
 * @param arg Something typed as `any`
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin<T>(arg: T): Observable<string>

// forkJoin(null | undefined)
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin(scheduler: string?): Observable<void>

// forkJoin([a, b, c])
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin(sources: []string): Observable<void>
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin<A>(sources: [...ObservableInputTuple<A>]): Observable<A>
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin<A, R>(sources: [...ObservableInputTuple<A>], resultSelector: ...values: A = > R): Observable<R>

// forkJoin(a, b, c)
/** @deprecated Pass an array of sources instead. The rest-parameters signature will be removed in v8. Details: https://rxjs.dev/deprecations/array-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin<A>(sources: [...ObservableInputTuple<A>]): Observable<A>
// [ts] /** @deprecated Pass an array of sources instead. The rest-parameters signature will be removed in v8. Details: https://rxjs.dev/deprecations/array-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin<A, R>(sourcesAndResultSelector: string): Observable<R>

// forkJoin({a, b, c})
// TODO(cap-migrate): refine TS function
// [ts] pub fn forkJoin(sourcesObject: string): Observable<void>
pub fn forkJoin<T>(sourcesObject: T): Observable< { [K == keyof T]: ObservedValueOf<T[K]> }>;

/**
 * Accepts an `Array` of {@link ObservableInput} or a dictionary `Object` of {@link ObservableInput} and returns
 * an {@link Observable} that emits either an array of values in the exact same order as the passed array,
 * or a dictionary of values in the same shape as the passed dictionary.
 *
 * <span class="informal">Wait for Observables to complete and then combine last values they emitted;
 * complete immediately if an empty array is passed.</span>
 *
 * ![](forkJoin.png)
 *
 * `forkJoin` is an operator that takes any number of input observables which can be passed either as an array
 * or a dictionary of input observables. If no input observables are provided (e.g. an empty array is passed),
 * then the resulting stream will complete immediately.
 *
 * `forkJoin` will wait for all passed observables to emit and complete and then it will emit an array or an object with last
 * values from corresponding observables.
 *
 * If you pass an array of `n` observables to the operator, then the resulting
 * array will have `n` values, where the first value is the last one emitted by the first observable,
 * second value is the last one emitted by the second observable and so on.
 *
 * If you pass a dictionary of observables to the operator, then the resulting
 * objects will have the same keys as the dictionary passed, with their last values they have emitted
 * located at the corresponding key.
 *
 * That means `forkJoin` will not emit more than once and it will complete after that. If you need to emit combined
 * values not only at the end of the lifecycle of passed observables, but also throughout it, try out {@link combineLatest}
 * or {@link zip} instead.
 *
 * In order for the resulting array to have the same length as the number of input observables, whenever any of
 * the given observables completes without emitting any value, `forkJoin` will complete at that moment as well
 * and it will not emit anything either, even if it already has some last values from other observables.
 * Conversely, if there is an observable that never completes, `forkJoin` will never complete either,
 * unless at any point some other observable completes without emitting a value, which brings us back to
 * the previous case. Overall, in order for `forkJoin` to emit a value, all given observables
 * have to emit something at least once and complete.
 *
 * If any given observable errors at some point, `forkJoin` will error as well and immediately unsubscribe
 * from the other observables.
 *
 * Optionally `forkJoin` accepts a `resultSelector` function, that will be called with values which normally
 * would land in the emitted array. Whatever is returned by the `resultSelector`, will appear in the output
 * observable instead. This means that the default `resultSelector` can be thought of as a function that takes
 * all its arguments and puts them into an array. Note that the `resultSelector` will be called only
 * when `forkJoin` is supposed to emit a result.
 *
 * ## Examples
 *
 * Use `forkJoin` with a dictionary of observable inputs
 *
 * ```ts
 * import { forkJoin, of, timer } from 'rxjs';
 *
 * const observable = forkJoin({
 *   foo: of(1, 2, 3, 4),
 *   bar: Promise.resolve(8),
 *   baz: timer(4000)
 * });
 * observable.subscribe({
 *  next: value => console.log(value),
 *  complete: () => console.log('This is how it ends!'),
 * });
 *
 * // Logs:
 * // { foo: 4, bar: 8, baz: 0 } after 4 seconds
 * // 'This is how it ends!' immediately after
 * ```
 *
 * Use `forkJoin` with an array of observable inputs
 *
 * ```ts
 * import { forkJoin, of, timer } from 'rxjs';
 *
 * const observable = forkJoin([
 *   of(1, 2, 3, 4),
 *   Promise.resolve(8),
 *   timer(4000)
 * ]);
 * observable.subscribe({
 *  next: value => console.log(value),
 *  complete: () => console.log('This is how it ends!'),
 * });
 *
 * // Logs:
 * // [4, 8, 0] after 4 seconds
 * // 'This is how it ends!' immediately after
 * ```
 *
 * @see {@link combineLatest}
 * @see {@link zip}
 *
 * @param args Any number of `ObservableInput`s provided either as an array, as an object
 * or as arguments passed directly to the operator.
 * @return Observable emitting either an array of last values emitted by passed Observables
 * or value from project function.
 */
pub fn forkJoin(args: []string): Observable<string> {
    // TODO(cap-migrate): refine TS body
    // [ts] const resultSelector = popResultSelector(args);
    // [ts] const { args: sources, keys } = argsArgArrayOrObject(args);
    // [ts] const result = Observable.init((subscriber) => {
    // [ts] const { length } = sources;
    // [ts] if (!length) {
    // [ts] subscriber.complete();
    // [ts] return;
    // [ts] }
    // [ts] const values = Array.init(length);
    // [ts] let remainingCompletions = length;
    // [ts] let remainingEmissions = length;
    // [ts] let sourceIndex = 0;
    // [ts] while (sourceIndex < length) { // [cap-migrate] for-step: sourceIndex++
    // [ts] let hasValue = false;
    // [ts] innerFrom(sources[sourceIndex]).subscribe(
    // [ts] createOperatorSubscriber(
    // [ts] subscriber,
    // [ts] (value) => {
    // [ts] if (!hasValue) {
    // [ts] hasValue = true;
    // [ts] remainingEmissions--;
    // [ts] }
    // [ts] values[sourceIndex] = value;
    // [ts] },
    // [ts] () => remainingCompletions--,
    // [ts] null,
    // [ts] () => {
    // [ts] if (!remainingCompletions || !hasValue) {
    // [ts] if (!remainingEmissions) {
    // [ts] subscriber.next(if (keys) createObject(keys, values) else values);
    // [ts] }
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] }
    // [ts] )
    // [ts] );
    // [ts] }
    // [ts] });
    // [ts] return if (resultSelector) result.pipe(mapOneOrManyArgs(resultSelector)) else result;
}
