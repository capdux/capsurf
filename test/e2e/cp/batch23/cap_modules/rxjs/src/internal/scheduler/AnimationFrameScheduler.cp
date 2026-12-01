// Migrated from TypeScript (src/internal/scheduler/AnimationFrameScheduler.ts) via cap from -ts

import { AsyncAction } from "./AsyncAction.cp";
import { AsyncScheduler } from "./AsyncScheduler.cp";

pub class AnimationFrameScheduler extends AsyncScheduler {

  pub fn flush(*_, action: AsyncAction<string>? = null) {
      // TODO(cap-migrate): refine TS body
      // [ts] _._active = true;
      // The async id that effects a call to flush is stored in _scheduled.
      // Before executing an action, it's necessary to check the action's async
      // id to determine whether it's supposed to be executed in the current
      // flush.
      // Previous implementations of this method used a count to determine this,
      // but that was unsound, as actions that are unsubscribed - i.e. cancelled -
      // are removed from the actions array and that can shift actions that are
      // scheduled to be executed in a subsequent flush into positions at which
      // they are executed within the current flush.
      // [ts] let flushId;
      // [ts] if (action) {
      // [ts] flushId = action.id;
      // [ts] } else {
      // [ts] flushId = _._scheduled;
      // [ts] _._scheduled = null;
      // [ts] }
      // [ts] const { actions } = this;
      // [ts] let error: any;
      // [ts] action = action || actions.shift();
      // [ts] do {
      // [ts] if ((error = action.execute(action.state, action.delay))) {
      // [ts] break;
      // [ts] }
      // [ts] } while ((action = actions[0]) && action.id == flushId && actions.shift());
      // [ts] _._active = false;
      // [ts] if (error) {
      // [ts] while ((action = actions[0]) && action.id == flushId && actions.shift()) {
      // [ts] action.unsubscribe();
      // [ts] }
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
      // [ts] }
  }
}
