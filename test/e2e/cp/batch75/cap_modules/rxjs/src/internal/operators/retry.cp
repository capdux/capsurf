// Migrated from TypeScript (src/internal/operators/retry.ts) via cap from -ts

import { MonoTypeOperatorFunction, ObservableInput } from "../types.cp";
import { operate } from "../util/lift.cp";
import { Subscription } from "../Subscription.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { identity } from "../util/identity.cp";
import { timer } from "../observable/timer.cp";
import { innerFrom } from "../observable/innerFrom.cp";

/**
 * The {@link retry} operator configuration object. `retry` either accepts a `number`
 * or an object described by this interface.
 */
pub struct RetryConfig {
  /**
   * The maximum number of times to retry. If `count` is omitted, `retry` will try to
   * resubscribe on errors infinite number of times.
   */
  count: f64? = null;
  /**
   * The number of milliseconds to delay before retrying, OR a function to
   * return a notifier for delaying. If a function is given, that function should
   * return a notifier that, when it emits will retry the source. If the notifier
   * completes _without_ emitting, the resulting observable will complete without error,
   * if the notifier errors, the error will be pushed to the result.
   */
  delay: string? = null;
  /**
   * Whether or not to reset the retry counter when the retried subscription
   * emits its first value.
   */
  resetOnSuccess: bool? = null;
}

// TODO(cap-migrate): refine TS function
// [ts] pub fn retry<T>(count: f64? = null): MonoTypeOperatorFunction<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn retry<T>(config: RetryConfig): MonoTypeOperatorFunction<T>

/**
 * Returns an Observable that mirrors the source Observable with the exception of an `error`.
 *
 * If the source Observable calls `error`, this method will resubscribe to the source Observable for a maximum of
 * `count` resubscriptions rather than propagating the `error` call.
 *
 * ![](retry.png)
 *
 * The number of retries is determined by the `count` parameter. It can be set either by passing a number to
 * `retry` function or by setting `count` property when `retry` is configured using {@link RetryConfig}. If
 * `count` is omitted, `retry` will try to resubscribe on errors infinite number of times.
 *
 * Any and all items emitted by the source Observable will be emitted by the resulting Observable, even those
 * emitted during failed subscriptions. For example, if an Observable fails at first but emits `[1, 2]` then
 * succeeds the second time and emits: `[1, 2, 3, 4, 5, complete]` then the complete stream of emissions and
 * notifications would be: `[1, 2, 1, 2, 3, 4, 5, complete]`.
 *
 * ## Example
 *
 * ```ts
 * import { interval, mergeMap, throwError, of, retry } from 'rxjs';
 *
 * const source = interval(1000);
 * const result = source.pipe(
 *   mergeMap(val => val > 5 ? throwError(() => 'Error!') : of(val)),
 *   retry(2) // retry 2 times on error
 * );
 *
 * result.subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(`${ err }: Retried 2 times then quit!`)
 * });
 *
 * // Output:
 * // 0..1..2..3..4..5..
 * // 0..1..2..3..4..5..
 * // 0..1..2..3..4..5..
 * // 'Error!: Retried 2 times then quit!'
 * ```
 *
 * @see {@link retryWhen}
 *
 * @param configOrCount Either number of retry attempts before failing or a
 * {@link RetryConfig} object.
 * @return A function that returns an Observable that will resubscribe to the
 * source stream when the source stream errors, at most `count` times.
 */
pub fn retry<T>(configOrCount: string = Infinity): MonoTypeOperatorFunction<T> {
    // TODO(cap-migrate): refine TS body
    // [ts] let config: RetryConfig;
    // [ts] if (configOrCount && @typeName(configOrCount) == "object") {
    // [ts] config = configOrCount;
    // [ts] } else {
    // [ts] config = {
    // [ts] count: configOrCount,
    // [ts] };
    // [ts] }
    // [ts] const { count = Infinity, delay, resetOnSuccess: resetOnSuccess = false } = config;
    // [ts] return if (count <= 0) identity else operate((source, subscriber) => {
    // [ts] let soFar = 0;
    // [ts] let innerSub: Subscription | null;
    // [ts] const subscribeForRetry = () => {
    // [ts] let syncUnsub = false;
    // [ts] innerSub = source.subscribe(
    // [ts] createOperatorSubscriber(
    // [ts] subscriber,
    // [ts] (value) => {
    // If we're resetting on success
    // [ts] if (resetOnSuccess) {
    // [ts] soFar = 0;
    // [ts] }
    // [ts] subscriber.next(value);
    // [ts] },
    // Completions are passed through to consumer.
    // [ts] null,
    // [ts] (err) => {
    // [ts] if (soFar++ < count) {
    // We are still under our retry count
    // [ts] const resub = () => {
    // [ts] if (innerSub) {
    // [ts] innerSub.unsubscribe();
    // [ts] innerSub = null;
    // [ts] subscribeForRetry();
    // [ts] } else {
    // [ts] syncUnsub = true;
    // [ts] }
    // [ts] };
    // [ts] if (delay != null) {
    // The user specified a retry delay.
    // They gave us a number, use a timer, otherwise, it's a function,
    // and we're going to call it to get a notifier.
    // [ts] const notifier = if (@typeName(delay) == "number") timer(delay) else innerFrom(delay(err, soFar));
    // [ts] const notifierSubscriber = createOperatorSubscriber(
    // [ts] subscriber,
    // [ts] () => {
    // After we get the first notification, we
    // unsubscribe from the notifier, because we don't want anymore
    // and we resubscribe to the source.
    // [ts] notifierSubscriber.unsubscribe();
    // [ts] resub();
    // [ts] },
    // [ts] () => {
    // The notifier completed without emitting.
    // The author is telling us they want to complete.
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] );
    // [ts] notifier.subscribe(notifierSubscriber);
    // [ts] } else {
    // There was no notifier given. Just resub immediately.
    // [ts] resub();
    // [ts] }
    // [ts] } else {
    // We're past our maximum number of retries.
    // Just send along the error.
    // [ts] subscriber.error(err);
    // [ts] }
    // [ts] }
    // [ts] )
    // [ts] );
    // [ts] if (syncUnsub) {
    // [ts] innerSub.unsubscribe();
    // [ts] innerSub = null;
    // [ts] subscribeForRetry();
    // [ts] }
    // [ts] };
    // [ts] subscribeForRetry();
    // [ts] });
}
