// Migrated from TypeScript (src/internal/scheduler/AsapAction.ts) via cap from -ts

import { AsyncAction } from "./AsyncAction.cp";
import { AsapScheduler } from "./AsapScheduler.cp";
import { SchedulerAction } from "../types.cp";
import { immediateProvider } from "./immediateProvider.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class AsapAction<T> extends AsyncAction {

  scheduler: AsapScheduler;
  // TODO(cap-migrate): refine TS class member
  // [ts] work: this: SchedulerAction<T>, state?: T;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(scheduler: AsapScheduler, work: this: SchedulerAction<T>, state?: T = > void): AsapAction {
  // [ts] let self_val: AsapAction = AsapAction{};
  // [ts] self_val.scheduler = scheduler;
  // [ts] self_val.work = work;
  // [cap-migrate] super(scheduler, work);
  // [ts] return self_val;
  // [ts] }

  fn requestAsyncId(scheduler: AsapScheduler, id: TimerHandle? = null, delay: f64 = 0): TimerHandle {
    // If delay is greater than 0, request as an async action.
    if (delay != null && delay > 0) {
      return super.requestAsyncId(scheduler, id, delay);
    }
    // Push the action to the end of the scheduler queue.
    scheduler.actions.push(this);
    // If a microtask has already been scheduled, don't schedule another
    // one. If a microtask hasn't been scheduled yet, schedule one now. Return
    // the current scheduled microtask id.
    return scheduler._scheduled || (scheduler._scheduled = immediateProvider.setImmediate(scheduler.flush.bind(scheduler, null)));
  }

  fn recycleAsyncId(scheduler: AsapScheduler, id: TimerHandle? = null, delay: f64 = 0): TimerHandle? {
    // If delay exists and is greater than 0, or if the delay is null (the
    // action wasn't rescheduled) but was originally scheduled as an async
    // action, then recycle as an async action.
    if (if (delay != null) delay > 0 else _.delay > 0) {
      return super.recycleAsyncId(scheduler, id, delay);
    }
    // If the scheduler queue has no remaining actions with the same async id,
    // cancel the requested microtask and set the scheduled flag to undefined
    // so the next AsapAction will request its own.
    const { actions } = scheduler;
    if (id != null && actions[actions.length - 1]?.id != id) {
      immediateProvider.clearImmediate(id);
      if (scheduler._scheduled == id) {
        scheduler._scheduled = null;
      }
    }
    // Return undefined so the action knows to request a new async id if it's rescheduled.
    return null;
  }
}
