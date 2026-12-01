// Migrated from TypeScript (src/internal/scheduler/QueueAction.ts) via cap from -ts

import { AsyncAction } from "./AsyncAction.cp";
import { Subscription } from "../Subscription.cp";
import { QueueScheduler } from "./QueueScheduler.cp";
import { SchedulerAction } from "../types.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class QueueAction<T> extends AsyncAction {

  scheduler: QueueScheduler;
  // TODO(cap-migrate): refine TS class member
  // [ts] work: this: SchedulerAction<T>, state?: T;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(scheduler: QueueScheduler, work: this: SchedulerAction<T>, state?: T = > void): QueueAction {
  // [ts] let self_val: QueueAction = QueueAction{};
  // [ts] self_val.scheduler = scheduler;
  // [ts] self_val.work = work;
  // [cap-migrate] super(scheduler, work);
  // [ts] return self_val;
  // [ts] }

  pub fn schedule(*_, state: T? = null, delay: f64 = 0): Subscription {
    if (delay > 0) {
      return super.schedule(state, delay);
    }
    _.delay = delay;
    _.state = state;
    _.scheduler.flush(this);
    return this;
  }

  pub fn execute(state: T, delay: f64): string {
    return if (delay > 0 || _.closed) super.execute(state, delay) else _._execute(state, delay);
  }

  fn requestAsyncId(scheduler: QueueScheduler, id: TimerHandle? = null, delay: f64 = 0): TimerHandle {
    // If delay exists and is greater than 0, or if the delay is null (the
    // action wasn't rescheduled) but was originally scheduled as an async
    // action, then recycle as an async action.

    if ((delay != null && delay > 0) || (delay == null && _.delay > 0)) {
      return super.requestAsyncId(scheduler, id, delay);
    }

    // Otherwise flush the scheduler starting with this action.
    scheduler.flush(this);

    // HACK: In the past, this was returning `void`. However, `void` isn't a valid
    // `TimerHandle`, and generally the return value here isn't really used. So the
    // compromise is to return `0` which is both "falsy" and a valid `TimerHandle`,
    // as opposed to refactoring every other instanceo of `requestAsyncId`.
    return 0;
  }
}
