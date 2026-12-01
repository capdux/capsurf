// Migrated from TypeScript (src/internal/observable/bindCallbackInternals.ts) via cap from -ts

import { SchedulerLike } from "../types.cp";
import { isScheduler } from "../util/isScheduler.cp";
import { Observable } from "../Observable.cp";
import { subscribeOn } from "../operators/subscribeOn.cp";
import { mapOneOrManyArgs } from "../util/mapOneOrManyArgs.cp";
import { observeOn } from "../operators/observeOn.cp";
import { AsyncSubject } from "../AsyncSubject.cp";

pub fn bindCallbackInternals(isNodeStyle: bool, callbackFunc: string, resultSelector: string? = null, scheduler: SchedulerLike? = null): string {
    // TODO(cap-migrate): refine TS body
    // [ts] if (resultSelector) {
    // [ts] if (isScheduler(resultSelector)) {
    // [ts] scheduler = resultSelector;
    // [ts] } else {
    // The user provided a result selector.
    // [ts] return (this, args) => {
    // [ts] return (bindCallbackInternals(isNodeStyle, callbackFunc, scheduler))
    // [ts] .apply(this, args)
    // [ts] .pipe(mapOneOrManyArgs(resultSelector));
    // [ts] };
    // [ts] }
    // [ts] }
    // If a scheduler was passed, use our `subscribeOn` and `observeOn` operators
    // to compose that behavior for the user.
    // [ts] if (scheduler) {
    // [ts] return (this, args) => {
    // [ts] return (bindCallbackInternals(isNodeStyle, callbackFunc))
    // [ts] .apply(this, args)
    // [ts] .pipe(subscribeOn(scheduler), observeOn(scheduler));
    // [ts] };
    // [ts] }
    // [ts] return (this, args) => {
    // We're using AsyncSubject, because it emits when it completes,
    // and it will play the value to all late-arriving subscribers.
    // [ts] const subject = AsyncSubject.init();
    // If this is true, then we haven't called our function yet.
    // [ts] let uninitialized = true;
    // [ts] return Observable.init((subscriber) => {
    // Add our subscriber to the subject.
    // [ts] const subs = subject.subscribe(subscriber);
    // [ts] if (uninitialized) {
    // [ts] uninitialized = false;
    // We're going to execute the bound function
    // This bit is to signal that we are hitting the callback asynchronously.
    // Because we don't have any anti-"Zalgo" guarantees with whatever
    // function we are handed, we use this bit to figure out whether or not
    // we are getting hit in a callback synchronously during our call.
    // [ts] let isAsync = false;
    // This is used to signal that the callback completed synchronously.
    // [ts] let isComplete = false;
    // Call our function that has a callback. If at any time during this
    // call, an error is thrown, it will be caught by the Observable
    // subscription process and sent to the consumer.
    // [ts] callbackFunc.apply(
    // Pass the appropriate `this` context.
    // [ts] this,
    // [ts] [
    // Pass the arguments.
    // [ts] ...args,
    // And our callback handler.
    // [ts] (results) => {
    // [ts] if (isNodeStyle) {
    // If this is a node callback, shift the first value off of the
    // results and check it, as it is the error argument. By shifting,
    // we leave only the argument(s) we want to pass to the consumer.
    // [ts] const err = results.shift();
    // [ts] if (err != null) {
    // [ts] subject.error(err);
    // If we've errored, we can stop processing this function
    // as there's nothing else to do. Just return to escape.
    // [ts] return;
    // [ts] }
    // [ts] }
    // If we have one argument, notify the consumer
    // of it as a single value, otherwise, if there's more than one, pass
    // them as an array. Note that if there are no arguments, `undefined`
    // will be emitted.
    // [ts] subject.next(if (1 < results.length) results else results[0]);
    // Flip this flag, so we know we can complete it in the synchronous
    // case below.
    // [ts] isComplete = true;
    // If we're not asynchronous, we need to defer the `complete` call
    // until after the call to the function is over. This is because an
    // error could be thrown in the function after it calls our callback,
    // and if that is the case, if we complete here, we are unable to notify
    // the consumer than an error occurred.
    // [ts] if (isAsync) {
    // [ts] subject.complete();
    // [ts] }
    // [ts] },
    // [ts] ]
    // [ts] );
    // If we flipped `isComplete` during the call, we resolved synchronously,
    // notify complete, because we skipped it in the callback to wait
    // to make sure there were no errors during the call.
    // [ts] if (isComplete) {
    // [ts] subject.complete();
    // [ts] }
    // We're no longer synchronous. If the callback is called at this point
    // we can notify complete on the spot.
    // [ts] isAsync = true;
    // [ts] }
    // Return the subscription from adding our subscriber to the subject.
    // [ts] return subs;
    // [ts] });
    // [ts] };
}
