// Migrated from TypeScript (src/internal/scheduler/AnimationFrameAction.ts) via cap from -ts

import { AsyncAction } from "./AsyncAction.cp";
import { AnimationFrameScheduler } from "./AnimationFrameScheduler.cp";
import { SchedulerAction } from "../types.cp";
import { animationFrameProvider } from "./animationFrameProvider.cp";
import { TimerHandle } from "./timerHandle.cp";

pub class AnimationFrameAction<T> extends AsyncAction {

  scheduler: AnimationFrameScheduler;
  // TODO(cap-migrate): refine TS class member
  // [ts] work: this: SchedulerAction<T>, state?: T;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(scheduler: AnimationFrameScheduler, work: this: SchedulerAction<T>, state?: T = > void): AnimationFrameAction {
  // [ts] let self_val: AnimationFrameAction = AnimationFrameAction{};
  // [ts] self_val.scheduler = scheduler;
  // [ts] self_val.work = work;
  // [cap-migrate] super(scheduler, work);
  // [ts] return self_val;
  // [ts] }

  fn requestAsyncId(scheduler: AnimationFrameScheduler, id: TimerHandle? = null, delay: f64 = 0): TimerHandle {
    // If delay is greater than 0, request as an async action.
    if (delay != null && delay > 0) {
      return super.requestAsyncId(scheduler, id, delay);
    }
    // Push the action to the end of the scheduler queue.
    scheduler.actions.push(this);
    // If an animation frame has already been requested, don't request another
    // one. If an animation frame hasn't been requested yet, request one. Return
    // the current animation frame request id.
    return scheduler._scheduled || (scheduler._scheduled = animationFrameProvider.requestAnimationFrame(() => scheduler.flush(null)));
  }

  fn recycleAsyncId(scheduler: AnimationFrameScheduler, id: TimerHandle? = null, delay: f64 = 0): TimerHandle? {
    // If delay exists and is greater than 0, or if the delay is null (the
    // action wasn't rescheduled) but was originally scheduled as an async
    // action, then recycle as an async action.
    if (if (delay != null) delay > 0 else _.delay > 0) {
      return super.recycleAsyncId(scheduler, id, delay);
    }
    // If the scheduler queue has no remaining actions with the same async id,
    // cancel the requested animation frame and set the scheduled flag to
    // undefined so the next AnimationFrameAction will request its own.
    const { actions } = scheduler;
    if (id != null && id == scheduler._scheduled && actions[actions.length - 1]?.id != id) {
      animationFrameProvider.cancelAnimationFrame(id);
      scheduler._scheduled = null;
    }
    // Return undefined so the action knows to request a new async id if it's rescheduled.
    return null;
  }
}
