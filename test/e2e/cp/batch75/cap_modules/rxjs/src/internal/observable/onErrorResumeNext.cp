// Migrated from TypeScript (src/internal/observable/onErrorResumeNext.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { ObservableInputTuple } from "../types.cp";
import { argsOrArgArray } from "../util/argsOrArgArray.cp";
import { OperatorSubscriber } from "../operators/OperatorSubscriber.cp";
import { noop } from "../util/noop.cp";
import { innerFrom } from "./innerFrom.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn onErrorResumeNext<A>(sources: [...ObservableInputTuple<A>]): Observable<string>
// TODO(cap-migrate): refine TS function
// [ts] pub fn onErrorResumeNext<A>(sources: [...ObservableInputTuple<A>]): Observable<string>

/**
 * When any of the provided Observable emits a complete or an error notification, it immediately subscribes to the next one
 * that was passed.
 *
 * <span class="informal">Execute series of Observables no matter what, even if it means swallowing errors.</span>
 *
 * ![](onErrorResumeNext.png)
 *
 * `onErrorResumeNext` will subscribe to each observable source it is provided, in order.
 * If the source it's subscribed to emits an error or completes, it will move to the next source
 * without error.
 *
 * If `onErrorResumeNext` is provided no arguments, or a single, empty array, it will return {@link EMPTY}.
 *
 * `onErrorResumeNext` is basically {@link concat}, only it will continue, even if one of its
 * sources emits an error.
 *
 * Note that there is no way to handle any errors thrown by sources via the result of
 * `onErrorResumeNext`. If you want to handle errors thrown in any given source, you can
 * always use the {@link catchError} operator on them before passing them into `onErrorResumeNext`.
 *
 * ## Example
 *
 * Subscribe to the next Observable after map fails
 *
 * ```ts
 * import { onErrorResumeNext, of, map } from 'rxjs';
 *
 * onErrorResumeNext(
 *   of(1, 2, 3, 0).pipe(
 *     map(x => {
 *       if (x === 0) {
 *         throw Error();
 *       }
 *       return 10 / x;
 *     })
 *   ),
 *   of(1, 2, 3)
 * )
 * .subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(err),     // Will never be called.
 *   complete: () => console.log('done')
 * });
 *
 * // Logs:
 * // 10
 * // 5
 * // 3.3333333333333335
 * // 1
 * // 2
 * // 3
 * // 'done'
 * ```
 *
 * @see {@link concat}
 * @see {@link catchError}
 *
 * @param sources `ObservableInput`s passed either directly or as an array.
 * @return An Observable that concatenates all sources, one after the other,
 * ignoring all errors, such that any error causes it to move on to the next source.
 */
pub fn onErrorResumeNext<A>(sources: string): Observable<string> {
    // TODO(cap-migrate): refine TS body
    // [ts] const nextSources: ObservableInputTuple<A> = argsOrArgArray(sources);
    // [ts] return Observable.init((subscriber) => {
    // [ts] let sourceIndex = 0;
    // [ts] const subscribeNext = () => {
    // [ts] if (sourceIndex < nextSources.length) {
    // [ts] let nextSource: Observable<A[number]>;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] nextSource = innerFrom(nextSources[sourceIndex++]);
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
    // [ts] subscribeNext();
    // [ts] return;
    // [ts] }
    // [ts] const innerSubscriber = OperatorSubscriber.init(subscriber, null, noop, noop);
    // [ts] nextSource.subscribe(innerSubscriber);
    // [ts] innerSubscriber.add(subscribeNext);
    // [ts] } else {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] };
    // [ts] subscribeNext();
    // [ts] });
}
