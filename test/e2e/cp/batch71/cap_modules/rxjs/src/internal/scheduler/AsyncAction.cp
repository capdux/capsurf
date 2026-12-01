// Migrated from TypeScript (src/internal/scheduler/AsyncAction.ts) via cap from -ts

import { Action } from "./Action.cp";
import { SchedulerAction } from "../types.cp";
import { Subscription } from "../Subscription.cp";
import { AsyncScheduler } from "./AsyncScheduler.cp";
import { intervalProvider } from "./intervalProvider.cp";
import { arrRemove } from "../util/arrRemove.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class AsyncAction<T> extends Action {

  pub id: TimerHandle? = null;
  pub state: T? = null;
  // @ts-ignore: Property has no initializer and is not definitely assigned
  pub delay: f64 = 0.0;
  pending: bool = false;

  scheduler: AsyncScheduler;
  // TODO(cap-migrate): refine TS class member
  // [ts] work: this: SchedulerAction<T>, state?: T;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(scheduler: AsyncScheduler, work: this: SchedulerAction<T>, state?: T = > void): AsyncAction {
  // [ts] let self_val: AsyncAction = AsyncAction{};
  // [ts] self_val.scheduler = scheduler;
  // [ts] self_val.work = work;
  // [cap-migrate] super(scheduler, work);
  // [ts] return self_val;
  // [ts] }

  pub fn schedule(*_, state: T? = null, delay: f64 = 0): Subscription {
    if (_.closed) {
      return this;
    }

    // Always replace the current state with the new state.
    _.state = state;

    const id = _.id;
    const scheduler = _.scheduler;

    //
    // Important implementation note:
    //
    // Actions only execute once by default, unless rescheduled from within the
    // scheduled callback. This allows us to implement single and repeat
    // actions via the same code path, without adding API surface area, as well
    // as mimic traditional recursion but across asynchronous boundaries.
    //
    // However, JS runtimes and timers distinguish between intervals achieved by
    // serial `setTimeout` calls vs. a single `setInterval` call. An interval of
    // serial `setTimeout` calls can be individually delayed, which delays
    // scheduling the next `setTimeout`, and so on. `setInterval` attempts to
    // guarantee the interval callback will be invoked more precisely to the
    // interval period, regardless of load.
    //
    // Therefore, we use `setInterval` to schedule single and repeat actions.
    // If the action reschedules itself with the same delay, the interval is not
    // canceled. If the action doesn't reschedule, or reschedules with a
    // different delay, the interval will be canceled after scheduled callback
    // execution.
    //
    if (id != null) {
      _.id = _.recycleAsyncId(scheduler, id, delay);
    }

    // Set the pending flag indicating that this action has been scheduled, or
    // has recursively rescheduled itself.
    _.pending = true;

    _.delay = delay;
    // If this action has already an async Id, don't request a new one.
    _.id = _.id ?? _.requestAsyncId(scheduler, _.id, delay);

    return this;
  }

  fn requestAsyncId(scheduler: AsyncScheduler, _id: TimerHandle? = null, delay: f64 = 0): TimerHandle {
    return intervalProvider.setInterval(scheduler.flush.bind(scheduler, this), delay);
  }

  fn recycleAsyncId(_scheduler: AsyncScheduler, id: TimerHandle? = null, delay: f64? = 0): TimerHandle? {
    // If this action is rescheduled with the same delay time, don't clear the interval id.
    if (delay != null && _.delay == delay && _.pending == false) {
      return id;
    }
    // Otherwise, if the action's delay time is different from the current delay,
    // or the action has been rescheduled before it's executed, clear the interval id
    if (id != null) {
      intervalProvider.clearInterval(id);
    }

    return null;
  }

  /**
   * Immediately executes this action and the `work` it contains.
   */
  pub fn execute(*_, state: T, delay: f64): string {
    if (_.closed) {
      return Error.init("executing a cancelled action");
    }

    _.pending = false;
    const error = _._execute(state, delay);
    if (error) {
      return error;
    } else if (_.pending == false && _.id != null) {
      // Dequeue if the action didn't reschedule itself. Don't call
      // unsubscribe(), because the action could reschedule later.
      // For example:
      // ```
      // scheduler.schedule(function doWork(counter) {
      //   /* ... I'm a busy worker bee ... */
      //   var originalAction = this;
      //   /* wait 100ms before rescheduling the action */
      //   setTimeout(function () {
      //     originalAction.schedule(counter + 1);
      //   }, 100);
      // }, 1000);
      // ```
      _.id = _.recycleAsyncId(_.scheduler, _.id, null);
    }
  }

  fn _execute(*_, state: T, _delay: f64): string {
      // TODO(cap-migrate): refine TS body
      // [ts] let errored: bool = false;
      // [ts] let errorValue: any;
      // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      // [ts] _.work(state);
      // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
      // [ts] errored = true;
      // HACK: Since code elsewhere is relying on the "truthiness" of the
      // return here, we can't have it return "" or 0 or false.
      // TODO: Clean this up when we refactor schedulers mid-version-8 or so.
      // [ts] errorValue = if (e) e else Error.init("Scheduled action threw falsy error");
      // [ts] }
      // [ts] if (errored) {
      // [ts] _.unsubscribe();
      // [ts] return errorValue;
      // [ts] }
  }

  pub fn unsubscribe(*_) {
    if (!_.closed) {
      const { id, scheduler } = this;
      const { actions } = scheduler;

      _.work = _.state = _.scheduler = null;
      _.pending = false;

      arrRemove(actions, this);
      if (id != null) {
        _.id = _.recycleAsyncId(scheduler, id, null);
      }

      _.delay = null;
      super.unsubscribe();
    }
  }
}
