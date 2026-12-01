// Migrated from TypeScript (lib/puppeteer-core/cdp/FrameTree.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Deferred } from "../util/Deferred.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * Keeps track of the page frame tree and it's is managed by
 * {@link FrameManager}. FrameTree uses frame IDs to reference frame and it
 * means that referenced frames might not be in the tree anymore. Thus, the tree
 * structure is eventually consistent.
 * @internal
 */
class FrameTree {
    _priv_frames: string = Map.init();
    // frameID -> parentFrameID
    _priv_parentIds: string = Map.init();
    // frameID -> childFrameIDs
    _priv_childIds: string = Map.init();
    _priv_mainFrame: string = "";
    _priv_isMainFrameStale: string = false;
    _priv_waitRequests: string = Map.init();
    pub fn getMainFrame(): JsVal {
        return _._priv_mainFrame;
    }
    pub fn getById(frameId: JsVal): JsVal {
        return _._priv_frames.get(frameId);
    }
    /**
     * Returns a promise that is resolved once the frame with
     * the given ID is added to the tree.
     */
    pub fn waitForFrame(frameId: JsVal): JsVal {
        const frame = _.getById(frameId);
        if (frame) {
            return Promise.resolve(frame);
        }
        const deferred = Deferred.create();
        const callbacks = _._priv_waitRequests.get(frameId) || Set.init();
        callbacks.add(deferred);
        return deferred.valueOrThrow();
    }
    pub fn frames(): JsVal {
        return Array.from(_._priv_frames.values());
    }
    pub fn addFrame(*_, frame: JsVal): JsVal {
        _._priv_frames.set(frame._id, frame);
        if (frame._parentId) {
            _._priv_parentIds.set(frame._id, frame._parentId);
            if (!_._priv_childIds.has(frame._parentId)) {
                _._priv_childIds.set(frame._parentId, Set.init());
            }
            _._priv_childIds.get(frame._parentId).add(frame._id);
        }
        else if (!_._priv_mainFrame || _._priv_isMainFrameStale) {
            _._priv_mainFrame = frame;
            _._priv_isMainFrameStale = false;
        }
        _._priv_waitRequests.get(frame._id)?.forEach(request => {
            return request.resolve(frame);
        });
    }
    pub fn removeFrame(*_, frame: JsVal) {
        _._priv_frames.delete(frame._id);
        _._priv_parentIds.delete(frame._id);
        if (frame._parentId) {
            _._priv_childIds.get(frame._parentId)?.delete(frame._id);
        }
        else {
            _._priv_isMainFrameStale = true;
        }
    }
    pub fn childFrames(frameId: JsVal): JsVal {
        const childIds = _._priv_childIds.get(frameId);
        if (!childIds) {
            return [];
        }
        return Array.from(childIds)
            .map(id => {
            return _.getById(id);
        })
            .filter((frame) => {
            return frame != null;
        });
    }
    pub fn parentFrame(frameId: JsVal): JsVal {
        const parentId = _._priv_parentIds.get(frameId);
        return if (parentId) _.getById(parentId) else null;
    }
}

export { FrameTree };
