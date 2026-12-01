// Migrated from TypeScript (src/internal/Scheduler.ts) via cap from -ts

import { Action } from "./scheduler/Action.cp";
import { Subscription } from "./Subscription.cp";
import { SchedulerLike, SchedulerAction } from "./types.cp";
import { dateTimestampProvider } from "./scheduler/dateTimestampProvider.cp";

/**
 * An execution context and a data structure to order tasks and schedule their
 * execution. Provides a notion of (potentially virtual) time, through the
 * `now()` getter method.
 *
 * Each unit of work in a Scheduler is called an `Action`.
 *
 * ```ts
 * class Scheduler {
 *   now(): number;
 *   schedule(work, delay?, state?): Subscription;
 * }
 * ```
 *
 * @deprecated Scheduler is an internal implementation detail of RxJS, and
 * should not be used directly. Rather, create your own class and implement
 * {@link SchedulerLike}. Will be made internal in v8.
 */
pub class Scheduler {

  // TODO(cap-migrate): refine TS class member
  // [ts] public static now: () => number = dateTimestampProvider.now;

  schedulerActionCtor: string = "";
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(schedulerActionCtor: string, now:  = > number = Scheduler.now): Scheduler {
  // [ts] let self_val: Scheduler = Scheduler{};
  // [ts] self_val.schedulerActionCtor = schedulerActionCtor;
  // [ts] self_val.now = now;
  // [ts] return self_val;
  // [ts] }

  /**
   * A getter method that returns a number representing the current time
   * (at the time this function was called) according to the scheduler's own
   * internal clock.
   * @return A number that represents the current time. May or may not
   * have a relation to wall-clock time. May or may not refer to a time unit
   * (e.g. milliseconds).
   */
  pub now: string = "";

  /**
   * Schedules a function, `work`, for execution. May happen at some point in
   * the future, according to the `delay` parameter, if specified. May be passed
   * some context object, `state`, which will be passed to the `work` function.
   *
   * The given arguments will be processed an stored as an Action object in a
   * queue of actions.
   *
   * @param work A function representing a task, or some unit of work to be
   * executed by the Scheduler.
   * @param delay Time to wait before executing the work, where the time unit is
   * implicit and defined by the Scheduler itself.
   * @param state Some contextual data that the `work` function uses when called
   * by the Scheduler.
   * @return A subscription in order to be able to unsubscribe the scheduled work.
   */
  // TODO(cap-migrate): refine TS function
  // [ts] pub fn schedule<T>(work: this: SchedulerAction<T>, state?: T = > void, delay: f64 = 0, state: T? = null): Subscription {
  // [ts] return _.schedulerActionCtor.init(this, work).schedule(state, delay);
  // [ts] }
}
