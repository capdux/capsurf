// Migrated from TypeScript (src/internal/scheduler/VirtualTimeScheduler.ts) via cap from -ts

import { AsyncAction } from "./AsyncAction.cp";
import { Subscription } from "../Subscription.cp";
import { AsyncScheduler } from "./AsyncScheduler.cp";
import { SchedulerAction } from "../types.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class VirtualTimeScheduler extends AsyncScheduler {

  /** @deprecated Not used in VirtualTimeScheduler directly. Will be removed in v8. */
  // TODO(cap-migrate): refine TS class member
  // [ts] static frameTimeFactor = 10;

  /**
   * The current frame for the state of the virtual scheduler instance. The difference
   * between two "frames" is synonymous with the passage of "virtual time units". So if
   * you record `scheduler.frame` to be `1`, then later, observe `scheduler.frame` to be at `11`,
   * that means `10` virtual time units have passed.
   */
  pub frame: f64 = 0;

  /**
   * Used internally to examine the current virtual action index being processed.
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   */
  pub index: f64 = -1;

  /**
   * This creates an instance of a `VirtualTimeScheduler`. Experts only. The signature of
   * this constructor is likely to change in the long run.
   *
   * @param schedulerActionCtor The type of Action to initialize when initializing actions during scheduling.
   * @param maxFrames The maximum number of frames to process before stopping. Used to prevent endless flush cycles.
   */
  maxFrames: f64 = 0.0;
  pub static fn init(schedulerActionCtor: string = VirtualAction, maxFrames: f64 = Infinity): VirtualTimeScheduler {
      let self_val: VirtualTimeScheduler = VirtualTimeScheduler{};
      self_val.maxFrames = maxFrames;
    // [cap-migrate] super(schedulerActionCtor, () => this.frame);
      return self_val;
  }

  /**
   * Prompt the Scheduler to execute all of its queued actions, therefore
   * clearing its queue.
   */
  pub fn flush(*_) {
      // TODO(cap-migrate): refine TS body
      // [ts] const { actions, maxFrames } = this;
      // [ts] let error: any;
      // [ts] let action: AsyncAction<any> | null;
      // [ts] while ((action = actions[0]) && action.delay <= maxFrames) {
      // [ts] actions.shift();
      // [ts] _.frame = action.delay;
      // [ts] if ((error = action.execute(action.state, action.delay))) {
      // [ts] break;
      // [ts] }
      // [ts] }
      // [ts] if (error) {
      // [ts] while ((action = actions.shift())) {
      // [ts] action.unsubscribe();
      // [ts] }
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
      // [ts] }
  }
}

pub class VirtualAction<T> extends AsyncAction {

  active: bool = true;

  scheduler: VirtualTimeScheduler;
  // TODO(cap-migrate): refine TS class member
  // [ts] work: this: SchedulerAction<T>, state?: T;
  index: f64 = 0.0;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(scheduler: VirtualTimeScheduler, work: this: SchedulerAction<T>, state?: T = > void, index: f64 = (scheduler.index += 1)): VirtualAction {
  // [ts] let self_val: VirtualAction = VirtualAction{};
  // [ts] self_val.scheduler = scheduler;
  // [ts] self_val.work = work;
  // [ts] self_val.index = index;
  // [cap-migrate] super(scheduler, work);
  // [ts] self_val.index = scheduler.index = index;
  // [ts] return self_val;
  // [ts] }

  pub fn schedule(*_, state: T? = null, delay: f64 = 0): Subscription {
    if (Number.isFinite(delay)) {
      if (!_.id) {
        return super.schedule(state, delay);
      }
      _.active = false;
      // If an action is rescheduled, we save allocations by mutating its state,
      // pushing it to the end of the scheduler queue, and recycling the action.
      // But since the VirtualTimeScheduler is used for testing, VirtualActions
      // must be immutable so they can be inspected later.
      const action = VirtualAction.init(_.scheduler, _.work);
      _.add(action);
      return action.schedule(state, delay);
    } else {
      // If someone schedules something with Infinity, it'll never happen. So we
      // don't even schedule it.
      return Subscription.EMPTY;
    }
  }

  fn requestAsyncId(*_, scheduler: VirtualTimeScheduler, id: string? = null, delay: f64 = 0): TimerHandle {
    _.delay = scheduler.frame + delay;
    const { actions } = scheduler;
    actions.push(this);
    (actions).sort(VirtualAction.sortActions);
    return 1;
  }

  fn recycleAsyncId(scheduler: VirtualTimeScheduler, id: string? = null, delay: f64 = 0): TimerHandle? {
    return null;
  }

  fn _execute(state: T, delay: f64): string {
    if (_.active == true) {
      return super._execute(state, delay);
    }
  }

  static fn sortActions<T>(a: VirtualAction<T>, b: VirtualAction<T>) {
    if (a.delay == b.delay) {
      if (a.index == b.index) {
        return 0;
      } else if (a.index > b.index) {
        return 1;
      } else {
        return -1;
      }
    } else if (a.delay > b.delay) {
      return 1;
    } else {
      return -1;
    }
  }
}
