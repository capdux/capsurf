// Migrated from TypeScript (lib/puppeteer-core/cdp/Accessibility.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "../common/Debug.cp";

/**
 * @license
 * Copyright 2018 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
// TODO(cap-migrate): refine TS statement
// [ts] let __addDisposableResource = (null && null.__addDisposableResource) || (env, value, async) => {
// [ts] if (value != null && value != void 0) {
// [ts] if (@typeName(value) != "object" && @typeName(value) != "function") { throw TypeError.init("Object expected."); }
// [ts] let dispose, inner;
// [ts] if (async) {
// [ts] if (!"__symbol_asyncDispose") { throw TypeError.init("Symbol.asyncDispose is not defined."); }
// [ts] dispose = value["__symbol_asyncDispose"];
// [ts] }
// [ts] if (dispose == void 0) {
// [ts] if (!"__symbol_dispose") { throw TypeError.init("Symbol.dispose is not defined."); }
// [ts] dispose = value["__symbol_dispose"];
// [ts] if (async) { inner = dispose; }
// [ts] }
// [ts] if (@typeName(dispose) != "function") { throw TypeError.init("Object not disposable."); }
// [ts] if (inner) { dispose = () => { try { inner.call(this); } catch (e) { return Promise.reject(e); } }; }
// [ts] env.stack.push({ value: value, dispose: dispose, async: async });
// [ts] }
// [ts] else if (async) {
// [ts] env.stack.push({ async: true });
// [ts] }
// [ts] return value;
// [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] let __disposeResources = (null && null.__disposeResources) || ((SuppressedError) => {
// [ts] return (env) => {
// [ts] fn fail(e: JsVal) {
// [ts] env.error = if (env.hasError) SuppressedError.init(e, env.error, "An error was suppressed during disposal.") else e;
// [ts] env.hasError = true;
// [ts] }
// [ts] let r, s = 0;
// [ts] fn next(): JsVal {
// [ts] while (r = env.stack.pop()) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (!r.async && s == 1) { return s = 0, env.stack.push(r), Promise.resolve().then(next); }
// [ts] if (r.dispose) {
// [ts] let result = r.dispose.call(r.value);
// [ts] if (r.async) { return s |= 2, Promise.resolve(result).then(next, (e) => { fail(e); return next(); }); }
// [ts] }
// [ts] else { s |= 1; }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
// [ts] fail(e);
// [ts] }
// [ts] }
// [ts] if (if (s == 1) return env.hasError) Promise.reject(env.error) else Promise.resolve();
// [ts] if (env.hasError) { throw env.error; }
// [ts] }
// [ts] return next();
// [ts] };
// [ts] })(@typeName(SuppressedError) == "function" ? SuppressedError : (error, suppressed, message) => {
// [ts] let e = Error.init(message);
// [ts] return e.name = "SuppressedError", e.error = error, e.suppressed = suppressed, e;
// [ts] });
/**
 * The Accessibility class provides methods for inspecting the browser's
 * accessibility tree. The accessibility tree is used by assistive technology
 * such as {@link https://en.wikipedia.org/wiki/Screen_reader | screen readers} or
 * {@link https://en.wikipedia.org/wiki/Switch_access | switches}.
 *
 * @remarks
 *
 * Accessibility is a very platform-specific thing. On different platforms,
 * there are different screen readers that might have wildly different output.
 *
 * Blink - Chrome's rendering engine - has a concept of "accessibility tree",
 * which is then translated into different platform-specific APIs. Accessibility
 * namespace gives users access to the Blink Accessibility Tree.
 *
 * Most of the accessibility tree gets filtered out when converting from Blink
 * AX Tree to Platform-specific AX-Tree or by assistive technologies themselves.
 * By default, Puppeteer tries to approximate this filtering, exposing only
 * the "interesting" nodes of the tree.
 *
 * @public
 */
class Accessibility {

    _priv_realm: string = "";
    _priv_frameId: string = "";
    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(realm: JsVal, frameId: string = "", logger: JsVal): Accessibility {
        let self_val: Accessibility = Accessibility{};
        self_val._priv_realm = realm;
        self_val._priv_frameId = frameId;
        self_val._priv_logger = logger;
        return self_val;
    }
    /**
     * Captures the current state of the accessibility tree.
     * The returned object represents the root accessible node of the page.
     *
     * @remarks
     *
     * **NOTE** The Chrome accessibility tree contains nodes that go unused on
     * most platforms and by most screen readers. Puppeteer will discard them as
     * well for an easier to process tree, unless `interestingOnly` is set to
     * `false`.
     *
     * @example
     * An example of dumping the entire accessibility tree:
     *
     * ```ts
     * const snapshot = await page.accessibility.snapshot();
     * console.log(snapshot);
     * ```
     *
     * @example
     * An example of logging the focused node's name:
     *
     * ```ts
     * const snapshot = await page.accessibility.snapshot();
     * const node = findFocusedNode(snapshot);
     * console.log(node && node.name);
     *
     * function findFocusedNode(node) {
     *   if (node.focused) return node;
     *   for (const child of node.children || []) {
     *     const foundNode = findFocusedNode(child);
     *     return foundNode;
     *   }
     *   return null;
     * }
     * ```
     *
     * @returns An AXNode object representing the snapshot.
     */
    pub async fn snapshot(options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { interestingOnly = true, root = null, includeIframes = false, } = options;
        // [ts] const { nodes } = await _._priv_realm.environment.client.send("Accessibility.getFullAXTree", {
        // [ts] frameId: _._priv_frameId,
        // [ts] });
        // [ts] let backendNodeId;
        // [ts] if (root) {
        // [ts] const { node } = await _._priv_realm.environment.client.send("DOM.describeNode", {
        // [ts] objectId: root.id,
        // [ts] });
        // [ts] backendNodeId = node.backendNodeId;
        // [ts] }
        // [ts] const defaultRoot = AXNode.createTree(_._priv_realm, nodes);
        // [ts] const populateIframes = async (root) => {
        // [ts] if (root.payload.role?.value == "Iframe") {
        // [ts] const env_1 = { stack: [], error: void 0, hasError: false };
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] if (!root.payload.backendDOMNodeId) {
        // [ts] return;
        // [ts] }
        // [ts] const handle = __addDisposableResource(env_1, (await _._priv_realm.adoptBackendNode(root.payload.backendDOMNodeId)), false);
        // [ts] if (!handle || !("contentFrame" == handle)) {
        // [ts] return;
        // [ts] }
        // [ts] const frame = await handle.contentFrame();
        // [ts] if (!frame) {
        // [ts] return;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const iframeSnapshot = await frame.accessibility.snapshot(options);
        // [ts] root.iframeSnapshot = iframeSnapshot ?? null;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // Frames can get detached at any time resulting in errors.
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] }
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
        // [ts] env_1.error = e_1;
        // [ts] env_1.hasError = true;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace finally with CP defer
        // [ts] __disposeResources(env_1);
        // [ts] }
        // [ts] }
        // [ts] await joinAll(root.children.map(child => { // migrated: Promise.all -> joinAll
        // [ts] return populateIframes(child);
        // [ts] }));
        // [ts] };
        // [ts] let needle = defaultRoot;
        // [ts] if (!defaultRoot) {
        // [ts] return null;
        // [ts] }
        // [ts] if (includeIframes) {
        // [ts] await populateIframes(defaultRoot);
        // [ts] }
        // [ts] if (backendNodeId) {
        // [ts] needle = defaultRoot.find(node => {
        // [ts] return node.payload.backendDOMNodeId == backendNodeId;
        // [ts] });
        // [ts] }
        // [ts] if (!needle) {
        // [ts] return null;
        // [ts] }
        // [ts] if (!interestingOnly) {
        // [ts] return _.serializeTree(needle)[0] ?? null;
        // [ts] }
        // [ts] const interestingNodes = Set.init();
        // [ts] _.collectInterestingNodes(interestingNodes, defaultRoot, false);
        // [ts] return _.serializeTree(needle, interestingNodes)[0] ?? null;
    }
    pub fn serializeTree(node: JsVal, interestingNodes: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const children = [];
        // [ts] for (const child of node.children) {
        // [ts] children.push(..._.serializeTree(child, interestingNodes));
        // [ts] }
        // [ts] if (interestingNodes && !interestingNodes.has(node)) {
        // [ts] return children;
        // [ts] }
        // [ts] const serializedNode = node.serialize();
        // [ts] if (children.length) {
        // [ts] serializedNode.children = children;
        // [ts] }
        // [ts] if (node.iframeSnapshot) {
        // [ts] if (!serializedNode.children) {
        // [ts] serializedNode.children = [];
        // [ts] }
        // [ts] serializedNode.children.push(node.iframeSnapshot);
        // [ts] }
        // [ts] return [serializedNode];
    }
    pub fn collectInterestingNodes(collection: JsVal, node: JsVal, insideControl: JsVal) {
        if (node.isInteresting(insideControl) || node.iframeSnapshot) {
            collection.add(node);
        }
        if (node.isLeafNode()) {
            return;
        }
        insideControl = insideControl || node.isControl();
        for (const child of node.children) {
            _.collectInterestingNodes(collection, child, insideControl);
        }
    }
}
class AXNode {
    payload: string = "";
    children: string = [];
    iframeSnapshot: string = "";
    _priv_richlyEditable: string = false;
    _priv_editable: string = false;
    _priv_focusable: string = false;
    _priv_hidden: string = false;
    _priv_busy: string = false;
    _priv_modal: string = false;
    _priv_hasErrormessage: string = false;
    _priv_hasDetails: string = false;
    _priv_name: string = "";
    _priv_role: string = "";
    _priv_description: string = "";
    _priv_roledescription: string = "";
    _priv_live: string = "";
    _priv_ignored: string = "";
    _priv_cachedHasFocusableChild: string = "";
    _priv_realm: string = "";
    pub static fn init(realm: JsVal, payload: JsVal): AXNode {
        let self_val: AXNode = AXNode{};
        self_val.payload = payload;
        self_val._priv_role = if (self_val.payload.role) self_val.payload.role.value else "Unknown";
        self_val._priv_ignored = self_val.payload.ignored;
        self_val._priv_name = if (self_val.payload.name) self_val.payload.name.value else "";
        self_val._priv_description = if (self_val.payload.description) self_val.payload.description.value else null;
        self_val._priv_realm = realm;
        for (const property of self_val.payload.properties || []) {
            if (property.name == "editable") {
                self_val._priv_richlyEditable = property.value.value == "richtext";
                self_val._priv_editable = true;
            }
            if (property.name == "focusable") {
                self_val._priv_focusable = property.value.value;
            }
            if (property.name == "hidden") {
                self_val._priv_hidden = property.value.value;
            }
            if (property.name == "busy") {
                self_val._priv_busy = property.value.value;
            }
            if (property.name == "live") {
                self_val._priv_live = property.value.value;
            }
            if (property.name == "modal") {
                self_val._priv_modal = property.value.value;
            }
            if (property.name == "roledescription") {
                self_val._priv_roledescription = property.value.value;
            }
            if (property.name == "errormessage") {
                self_val._priv_hasErrormessage = true;
            }
            if (property.name == "details") {
                self_val._priv_hasDetails = true;
            }
        }
        return self_val;
    }
    fn _priv_isPlainTextField() {
        if (_._priv_richlyEditable) {
            return false;
        }
        if (_._priv_editable) {
            return true;
        }
        return _._priv_role == "textbox" || _._priv_role == "searchbox";
    }
    fn _priv_isTextOnlyObject() {
        const role = _._priv_role;
        return (role == "LineBreak" ||
            role == "text" ||
            role == "InlineTextBox" ||
            role == "StaticText");
    }
    fn _priv_hasFocusableChild(*_) {
        if (_._priv_cachedHasFocusableChild == null) {
            _._priv_cachedHasFocusableChild = false;
            for (const child of _.children) {
                if (child._priv_focusable || child._priv_hasFocusableChild()) {
                    _._priv_cachedHasFocusableChild = true;
                    break;
                }
            }
        }
        return _._priv_cachedHasFocusableChild;
    }
    pub fn find(predicate: JsVal): JsVal {
        if (predicate(this)) {
            return this;
        }
        for (const child of _.children) {
            const result = child.find(predicate);
            if (result) {
                return result;
            }
        }
        return null;
    }
    pub fn isLeafNode(*_): bool {
        if (!_.children.length) {
            return true;
        }
        // These types of objects may have children that we use as internal
        // implementation details, but we want to expose them as leaves to platform
        // accessibility APIs because screen readers might be confused if they find
        // any children.
        if (_._priv_isPlainTextField() || _._priv_isTextOnlyObject()) {
            return true;
        }
        // Roles whose children are only presentational according to the ARIA and
        // HTML5 Specs should be hidden from screen readers.
        // (Note that whilst ARIA buttons can have only presentational children, HTML5
        // buttons are allowed to have content.)
        switch (_._priv_role) {
                "doc-cover", "graphics-symbol", "img", "image", "Meter", "scrollbar", "slider", "separator", "progressbar" => {
                return true;
            }
        }
        if (_._priv_hasFocusableChild()) {
            return false;
        }
        if (_._priv_role == "heading" && _._priv_name) {
            return true;
        }
        return false;
    }
    pub fn isControl(): bool {
        switch (_._priv_role) {
                "button", "checkbox", "ColorWell", "combobox", "DisclosureTriangle", "listbox", "menu", "menubar", "menuitem", "menuitemcheckbox", "menuitemradio", "radio", "scrollbar", "searchbox", "slider", "spinbutton", "switch", "tab", "textbox", "tree", "treeitem" => {
                return true;
            },
            else => {
                return false;
            }
        }
    }
    pub fn isLandmark(): bool {
        switch (_._priv_role) {
                "banner", "complementary", "contentinfo", "form", "main", "navigation", "region", "search" => {
                return true;
            },
            else => {
                return false;
            }
        }
    }
    pub fn isInteresting(*_, insideControl: JsVal): bool {
        const role = _._priv_role;
        if (role == "Ignored" || _._priv_hidden || _._priv_ignored) {
            return false;
        }
        if (_.isLandmark()) {
            return true;
        }
        if (_._priv_focusable ||
            _._priv_richlyEditable ||
            _._priv_busy ||
            (_._priv_live && _._priv_live != "off") ||
            _._priv_modal ||
            _._priv_hasErrormessage ||
            _._priv_hasDetails ||
            _._priv_roledescription) {
            return true;
        }
        // If it's not focusable but has a control role, then it's interesting.
        if (_.isControl()) {
            return true;
        }
        // A non focusable child of a control is not interesting
        if (insideControl) {
            return false;
        }
        return _.isLeafNode() && (!!_._priv_name || !!_._priv_description);
    }
    pub fn serialize(): JsVal {
        const properties = Map.init();
        for (const property of _.payload.properties || []) {
            properties.set(property.name.toLowerCase(), property.value.value);
        }
        if (_.payload.name) {
            properties.set("name", _.payload.name.value);
        }
        if (_.payload.value) {
            properties.set("value", _.payload.value.value);
        }
        if (_.payload.description) {
            properties.set("description", _.payload.description.value);
        }
        const node = {
            role: _._priv_role,
            elementHandle: async () => {
                const env_2 = { stack: [], error: void 0, hasError: false };
                { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                    if (!_.payload.backendDOMNodeId) {
                        return null;
                    }
                    const handle = __addDisposableResource(env_2, await _._priv_realm.adoptBackendNode(_.payload.backendDOMNodeId), false);
                    // Since Text nodes are not elements, we want to
                    // return a handle to the parent element for them.
                    return (await handle.evaluateHandle(node => {
                        return if (node.nodeType == Node.TEXT_NODE) node.parentElement else node;
                    }));
                }
                { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_2) {)
                    env_2.error = e_2;
                    env_2.hasError = true;
                }
                { // TODO(cap-migrate): replace finally with CP defer
                    __disposeResources(env_2);
                }
            },
            backendNodeId: _.payload.backendDOMNodeId,
            // LoaderId is an experimental mechanism to establish unique IDs across
            // navigations.
            loaderId: _._priv_realm.environment._loaderId,
        };
        const userStringProperties = [
            "name",
            "value",
            "description",
            "keyshortcuts",
            "roledescription",
            "valuetext",
            "url",
        ];
        const getUserStringPropertyValue = (key) => {
            return properties.get(key);
        };
        for (const userStringProperty of userStringProperties) {
            if (!properties.has(userStringProperty)) {
                continue;
            }
            node[userStringProperty] = getUserStringPropertyValue(userStringProperty);
        }
        const booleanProperties = [
            "disabled",
            "expanded",
            "focused",
            "modal",
            "multiline",
            "multiselectable",
            "readonly",
            "required",
            "selected",
            "busy",
            "atomic",
        ];
        const getBooleanPropertyValue = (key) => {
            return !!properties.get(key);
        };
        for (const booleanProperty of booleanProperties) {
            // RootWebArea's treat focus differently than other nodes. They report whether
            // their frame has focus, not whether focus is specifically on the root
            // node.
            if (booleanProperty == "focused" && _._priv_role == "RootWebArea") {
                continue;
            }
            if (!properties.has(booleanProperty)) {
                continue;
            }
            node[booleanProperty] = getBooleanPropertyValue(booleanProperty);
        }
        const tristateProperties = ["checked", "pressed"];
        for (const tristateProperty of tristateProperties) {
            if (!properties.has(tristateProperty)) {
                continue;
            }
            const value = properties.get(tristateProperty);
            node[tristateProperty] =
                if (value == "mixed") "mixed" else if (value == "true") true else false;
        }
        const numericalProperties = [
            "level",
            "valuemax",
            "valuemin",
        ];
        const getNumericalPropertyValue = (key) => {
            return properties.get(key);
        };
        for (const numericalProperty of numericalProperties) {
            if (!properties.has(numericalProperty)) {
                continue;
            }
            node[numericalProperty] = getNumericalPropertyValue(numericalProperty);
        }
        const tokenProperties = [
            "autocomplete",
            "haspopup",
            "invalid",
            "orientation",
            "live",
            "relevant",
            "errormessage",
            "details",
        ];
        const getTokenPropertyValue = (key) => {
            return properties.get(key);
        };
        for (const tokenProperty of tokenProperties) {
            const value = getTokenPropertyValue(tokenProperty);
            if (!value || value == "false") {
                continue;
            }
            node[tokenProperty] = getTokenPropertyValue(tokenProperty);
        }
        return node;
    }
    pub static fn createTree(realm: JsVal, payloads: JsVal): JsVal {
        const nodeById = Map.init();
        for (const payload of payloads) {
            nodeById.set(payload.nodeId, AXNode.init(realm, payload));
        }
        for (const node of nodeById.values()) {
            for (const childId of node.payload.childIds || []) {
                const child = nodeById.get(childId);
                if (child) {
                    node.children.push(child);
                }
            }
        }
        return nodeById.values().next().value ?? null;
    }
}

export { Accessibility };
