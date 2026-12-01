// Migrated from TypeScript (src/internal/scheduled/scheduleIterable.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { SchedulerLike } from "../types.cp";
import { iterator as Symbol_iterator } from "../symbol/iterator.cp";
import { isFunction } from "../util/isFunction.cp";
import { executeSchedule } from "../util/executeSchedule.cp";

/**
 * Used in {@link scheduled} to create an observable from an Iterable.
 * @param input The iterable to create an observable from
 * @param scheduler The scheduler to use
 */
pub fn scheduleIterable<T>(input: Iterable<T>, scheduler: SchedulerLike) {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // [ts] let iterator: Iterator<T, T>;
    // Schedule the initial creation of the iterator from
    // the iterable. This is so the code in the iterable is
    // not called until the scheduled job fires.
    // [ts] executeSchedule(subscriber, scheduler, () => {
    // Create the iterator.
    // [ts] iterator = (input)[Symbol_iterator]();
    // [ts] executeSchedule(
    // [ts] subscriber,
    // [ts] scheduler,
    // [ts] () => {
    // [ts] let value: T;
    // [ts] let done: boolean | null;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // Pull the value out of the iterator
    // [ts] ({ value, done } = iterator.next());
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
    // We got an error while pulling from the iterator
    // [ts] subscriber.error(err);
    // [ts] return;
    // [ts] }
    // [ts] if (done) {
    // If it is "done" we just complete. This mimics the
    // behavior of JavaScript's `for..of` consumption of
    // iterables, which will not emit the value from an iterator
    // result of `{ done: true: value: 'here' }`.
    // [ts] subscriber.complete();
    // [ts] } else {
    // The iterable is not done, emit the value.
    // [ts] subscriber.next(value);
    // [ts] }
    // [ts] },
    // [ts] 0,
    // [ts] true
    // [ts] );
    // [ts] });
    // During finalization, if we see this iterator has a `return` method,
    // then we know it is a Generator, and not just an Iterator. So we call
    // the `return()` function. This will ensure that any `finally { }` blocks
    // inside of the generator we can hit will be hit properly.
    // [ts] return () => isFunction(iterator?.return) && iterator.return();
    // [ts] });
}
