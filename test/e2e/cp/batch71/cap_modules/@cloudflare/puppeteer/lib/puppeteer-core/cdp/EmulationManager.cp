// Migrated from TypeScript (lib/puppeteer-core/cdp/EmulationManager.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { assert } from "../util/assert.cp";
import { invokeAtMostOnceForArguments } from "../util/decorators.cp";
import { isErrorLike } from "../util/ErrorLike.cp";

let __runInitializers = (null && null.__runInitializers) || (thisArg, initializers, value) => {
    let useValue = arguments.length > 2;
    let i = 0;
    while (i < initializers.length) { // [cap-migrate] for-step: i++
        value = if (useValue) initializers[i].call(thisArg, value) else initializers[i].call(thisArg);
    }
    return if (useValue) value else void 0;
};
// TODO(cap-migrate): refine TS statement
// [ts] let __esDecorate = (null && null.__esDecorate) || (ctor, descriptorIn, decorators, contextIn, initializers, extraInitializers) => {
// [ts] fn accept(f: bool): bool { if (f != void 0 && @typeName(f) != "function") throw TypeError.init("Function expected"); return f; }
// [ts] let kind = contextIn.kind, key = if (kind == "getter") "get" else if (kind == "setter") "set" else "value";
// [ts] let target = if (!descriptorIn && ctor) if (contextIn["static"]) ctor else ctor.prototype else null;
// [ts] let descriptor = descriptorIn || (if (target) Object.getOwnPropertyDescriptor(target, contextIn.name) else {});
// [ts] let _, done = false;
// [ts] let i = decorators.length - 1;
// [ts] while (i >= 0) { // [cap-migrate] for-step: i--
// [ts] let context = {};
// [ts] for (let p in contextIn) context[p] = if (p == "access") {} else contextIn[p];
// [ts] for (let p in contextIn.access) context.access[p] = contextIn.access[p];
// [ts] context.addInitializer = (f) => { if (done) throw TypeError.init("Cannot add initializers after decoration has completed"); extraInitializers.push(accept(f || null)); };
// [ts] let result = (0, decorators[i])(if (kind == "accessor") { get: descriptor.get, set: descriptor.set } else descriptor[key], context);
// [ts] if (kind == "accessor") {
// [ts] if (result == void 0) { continue; }
// [ts] if (result == null || @typeName(result) != "object") { throw TypeError.init("Object expected"); }
// [ts] if (_ = accept(result.get)) { descriptor.get = _; }
// [ts] if (_ = accept(result.set)) { descriptor.set = _; }
// [ts] if (_ = accept(result.init)) { initializers.unshift(_); }
// [ts] }
// [ts] else if (_ = accept(result)) {
// [ts] if (kind == "field") { initializers.unshift(_); }
// [ts] else { descriptor[key] = _; }
// [ts] }
// [ts] }
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (target) Object.defineProperty(target, contextIn.name, descriptor);
// [ts] done = true;
// [ts] };
let __setFunctionName = (null && null.__setFunctionName) || (f, name, prefix) => {
    if (@typeName(name) == "symbol") name = if (name.description) "[".concat(name.description, "]") else "";
    // TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: return Object.defineProperty(f, "name", { configurable: true, value: prefix ? "".concat(prefix, " ", name) : name });
};
/**
 * @internal
 */
class EmulatedState {
    _priv_state: string = "";
    _priv_clientProvider: string = "";
    _priv_updater: string = "";
    pub static fn init(initialState: JsVal, clientProvider: JsVal, updater: JsVal): EmulatedState {
        let self_val: EmulatedState = EmulatedState{};
        self_val._priv_state = initialState;
        self_val._priv_clientProvider = clientProvider;
        self_val._priv_updater = updater;
        self_val._priv_clientProvider.registerState(this);
        return self_val;
    }
    pub async fn setState(*_, state: JsVal) {
        _._priv_state = state;
        await _.sync();
    }
    pub fn get_state(): JsVal {
        return _._priv_state;
    }
    pub async fn sync(): JsVal {
        await joinAll(_._priv_clientProvider.clients().map(client => { // migrated: Promise.all -> joinAll
            return _._priv_updater(client, _._priv_state);
        }));
    }
}
/**
 * @internal
 */
// TODO(cap-migrate): refine TS statement
// [ts] let EmulationManager = (() => {
// [ts] let _instanceExtraInitializers = [];
// [ts] let _private_applyViewport_decorators;
// [ts] let _private_applyViewport_descriptor;
// [ts] let _private_emulateIdleState_decorators;
// [ts] let _private_emulateIdleState_descriptor;
// [ts] let _private_emulateTimezone_decorators;
// [ts] let _private_emulateTimezone_descriptor;
// [ts] let _private_emulateLocale_decorators;
// [ts] let _private_emulateLocale_descriptor;
// [ts] let _private_emulateVisionDeficiency_decorators;
// [ts] let _private_emulateVisionDeficiency_descriptor;
// [ts] let _private_emulateCpuThrottling_decorators;
// [ts] let _private_emulateCpuThrottling_descriptor;
// [ts] let _private_emulateMediaFeatures_decorators;
// [ts] let _private_emulateMediaFeatures_descriptor;
// [ts] let _private_emulateMediaType_decorators;
// [ts] let _private_emulateMediaType_descriptor;
// [ts] let _private_setGeolocation_decorators;
// [ts] let _private_setGeolocation_descriptor;
// [ts] let _private_setDefaultBackgroundColor_decorators;
// [ts] let _private_setDefaultBackgroundColor_descriptor;
// [ts] let _private_setJavaScriptEnabled_decorators;
// [ts] let _private_setJavaScriptEnabled_descriptor;
// [ts] let _private_emulateFocus_decorators;
// [ts] let _private_emulateFocus_descriptor;
// [ts] return class EmulationManager {
// [ts] static {
// [ts] const _metadata = if (@typeName(Symbol) == "function" && "__symbol_metadata") Object.create(null) else void 0;
// [ts] _private_applyViewport_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateIdleState_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateTimezone_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateLocale_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateVisionDeficiency_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateCpuThrottling_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateMediaFeatures_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateMediaType_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_setGeolocation_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_setDefaultBackgroundColor_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_setJavaScriptEnabled_decorators = [invokeAtMostOnceForArguments];
// [ts] _private_emulateFocus_decorators = [invokeAtMostOnceForArguments];
// [ts] __esDecorate(this, _private_applyViewport_descriptor = { value: __setFunctionName(async (client, viewportState) => {
// [ts] if (!viewportState.viewport) {
// [ts] await joinAll([ // migrated: Promise.all -> joinAll
// [ts] client.send("Emulation.clearDeviceMetricsOverride"),
// [ts] client.send("Emulation.setTouchEmulationEnabled", {
// [ts] enabled: false,
// [ts] }),
// [ts] ]).catch(err => {
// [ts] return _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
// [ts] });
// [ts] return;
// [ts] }
// [ts] const { viewport } = viewportState;
// [ts] const mobile = viewport.isMobile || false;
// [ts] const width = viewport.width;
// [ts] const height = viewport.height;
// [ts] const deviceScaleFactor = viewport.deviceScaleFactor ?? 1;
// [ts] const screenOrientation = if (viewport.isLandscape) { angle: 90, type: "landscapePrimary" } else { angle: 0, type: "portraitPrimary" };
// [ts] const hasTouch = viewport.hasTouch || false;
// [ts] await joinAll([ // migrated: Promise.all -> joinAll
// [ts] client
// [ts] .send("Emulation.setDeviceMetricsOverride", {
// [ts] mobile,
// [ts] width,
// [ts] height,
// [ts] deviceScaleFactor,
// [ts] screenOrientation,
// [ts] })
// [ts] .catch(err => {
// [ts] if (err.message.includes("Target does not support metrics override")) {
// [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
// [ts] return;
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw err;)
// [ts] }),
// [ts] client.send("Emulation.setTouchEmulationEnabled", {
// [ts] enabled: hasTouch,
// [ts] }),
// [ts] ]);
// [ts] }, "#applyViewport") }, _private_applyViewport_decorators, { kind: "method", name: "#applyViewport", static: false, private: true, access: { has: obj => _priv_applyViewport == obj, get: obj => obj._priv_applyViewport }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateIdleState_descriptor = { value: __setFunctionName(async (client, idleStateState) => {
// [ts] if (!idleStateState.active) {
// [ts] return;
// [ts] }
// [ts] if (idleStateState.overrides) {
// [ts] await client.send("Emulation.setIdleOverride", {
// [ts] isUserActive: idleStateState.overrides.isUserActive,
// [ts] isScreenUnlocked: idleStateState.overrides.isScreenUnlocked,
// [ts] });
// [ts] }
// [ts] else {
// [ts] await client.send("Emulation.clearIdleOverride");
// [ts] }
// [ts] }, "#emulateIdleState") }, _private_emulateIdleState_decorators, { kind: "method", name: "#emulateIdleState", static: false, private: true, access: { has: obj => _priv_emulateIdleState == obj, get: obj => obj._priv_emulateIdleState }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateTimezone_descriptor = { value: __setFunctionName(async (client, timezoneState) => {
// [ts] if (!timezoneState.active) {
// [ts] return;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] await client.send("Emulation.setTimezoneOverride", {
// [ts] timezoneId: timezoneState.timezoneId || "",
// [ts] });
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] if (isErrorLike(error) && error.message.includes("Invalid timezone")) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Invalid timezone ID: ${timezoneState.timezoneId}`);)
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }, "#emulateTimezone") }, _private_emulateTimezone_decorators, { kind: "method", name: "#emulateTimezone", static: false, private: true, access: { has: obj => _priv_emulateTimezone == obj, get: obj => obj._priv_emulateTimezone }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateLocale_descriptor = { value: __setFunctionName(async (client, localeState) => {
// [ts] if (!localeState.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setLocaleOverride", {
// [ts] locale: localeState.locale,
// [ts] });
// [ts] }, "#emulateLocale") }, _private_emulateLocale_decorators, { kind: "method", name: "#emulateLocale", static: false, private: true, access: { has: obj => _priv_emulateLocale == obj, get: obj => obj._priv_emulateLocale }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateVisionDeficiency_descriptor = { value: __setFunctionName(async (client, visionDeficiency) => {
// [ts] if (!visionDeficiency.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setEmulatedVisionDeficiency", {
// [ts] type: visionDeficiency.visionDeficiency || "none",
// [ts] });
// [ts] }, "#emulateVisionDeficiency") }, _private_emulateVisionDeficiency_decorators, { kind: "method", name: "#emulateVisionDeficiency", static: false, private: true, access: { has: obj => _priv_emulateVisionDeficiency == obj, get: obj => obj._priv_emulateVisionDeficiency }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateCpuThrottling_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setCPUThrottlingRate", {
// [ts] rate: state.factor ?? 1,
// [ts] });
// [ts] }, "#emulateCpuThrottling") }, _private_emulateCpuThrottling_decorators, { kind: "method", name: "#emulateCpuThrottling", static: false, private: true, access: { has: obj => _priv_emulateCpuThrottling == obj, get: obj => obj._priv_emulateCpuThrottling }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateMediaFeatures_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setEmulatedMedia", {
// [ts] features: state.mediaFeatures,
// [ts] });
// [ts] }, "#emulateMediaFeatures") }, _private_emulateMediaFeatures_decorators, { kind: "method", name: "#emulateMediaFeatures", static: false, private: true, access: { has: obj => _priv_emulateMediaFeatures == obj, get: obj => obj._priv_emulateMediaFeatures }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateMediaType_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setEmulatedMedia", {
// [ts] media: state.type || "",
// [ts] });
// [ts] }, "#emulateMediaType") }, _private_emulateMediaType_decorators, { kind: "method", name: "#emulateMediaType", static: false, private: true, access: { has: obj => _priv_emulateMediaType == obj, get: obj => obj._priv_emulateMediaType }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_setGeolocation_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setGeolocationOverride", state.geoLocation ? {
// [ts] longitude: state.geoLocation.longitude,
// [ts] latitude: state.geoLocation.latitude,
// [ts] accuracy: state.geoLocation.accuracy,
// [ts] } : null);
// [ts] }, "#setGeolocation") }, _private_setGeolocation_decorators, { kind: "method", name: "#setGeolocation", static: false, private: true, access: { has: obj => _priv_setGeolocation == obj, get: obj => obj._priv_setGeolocation }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_setDefaultBackgroundColor_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setDefaultBackgroundColorOverride", {
// [ts] color: state.color,
// [ts] });
// [ts] }, "#setDefaultBackgroundColor") }, _private_setDefaultBackgroundColor_decorators, { kind: "method", name: "#setDefaultBackgroundColor", static: false, private: true, access: { has: obj => _priv_setDefaultBackgroundColor == obj, get: obj => obj._priv_setDefaultBackgroundColor }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_setJavaScriptEnabled_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setScriptExecutionDisabled", {
// [ts] value: !state.javaScriptEnabled,
// [ts] });
// [ts] }, "#setJavaScriptEnabled") }, _private_setJavaScriptEnabled_decorators, { kind: "method", name: "#setJavaScriptEnabled", static: false, private: true, access: { has: obj => _priv_setJavaScriptEnabled == obj, get: obj => obj._priv_setJavaScriptEnabled }, metadata: _metadata }, null, _instanceExtraInitializers);
// [ts] __esDecorate(this, _private_emulateFocus_descriptor = { value: __setFunctionName(async (client, state) => {
// [ts] if (!state.active) {
// [ts] return;
// [ts] }
// [ts] await client.send("Emulation.setFocusEmulationEnabled", {
// [ts] enabled: state.enabled,
// [ts] });
// [ts] }, "#emulateFocus") }, _private_emulateFocus_decorators, { kind: "method", name: "#emulateFocus", static: false, private: true, access: { has: obj => _priv_emulateFocus == obj, get: obj => obj._priv_emulateFocus }, metadata: _metadata }, null, _instanceExtraInitializers);
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: if (_metadata) Object.defineProperty(this, Symbol.metadata, { enumerable: true, configurable: true, writable: true, value: _metadata });
// [ts] }
// [ts] _priv_client = __runInitializers(this, _instanceExtraInitializers);
// [ts] _priv_emulatingMobile = false;
// [ts] _priv_hasTouch = false;
// [ts] _priv_states = [];
// [ts] _priv_viewportState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_applyViewport);
// [ts] _priv_idleOverridesState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateIdleState);
// [ts] _priv_timezoneState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateTimezone);
// [ts] _priv_localeState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateLocale);
// [ts] _priv_visionDeficiencyState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateVisionDeficiency);
// [ts] _priv_cpuThrottlingState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateCpuThrottling);
// [ts] _priv_mediaFeaturesState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateMediaFeatures);
// [ts] _priv_mediaTypeState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_emulateMediaType);
// [ts] _priv_geoLocationState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_setGeolocation);
// [ts] _priv_defaultBackgroundColorState = EmulatedState.init({
// [ts] active: false,
// [ts] }, this, _._priv_setDefaultBackgroundColor);
// [ts] _priv_javascriptEnabledState = EmulatedState.init({
// [ts] javaScriptEnabled: true,
// [ts] active: false,
// [ts] }, this, _._priv_setJavaScriptEnabled);
// [ts] _priv_focusState = EmulatedState.init({
// [ts] enabled: true,
// [ts] active: false,
// [ts] }, this, _._priv_emulateFocus);
// [ts] _priv_secondaryClients = Set.init();
// [ts] _priv_logger;
// [ts] constructor: (client, logger) => {
// [ts] _._priv_logger = logger;
// [ts] _._priv_client = client;
// [ts] }
// [ts] updateClient: (client) => {
// [ts] _._priv_client = client;
// [ts] _._priv_secondaryClients.delete(client);
// [ts] }
// [ts] registerState: (state) => {
// [ts] _._priv_states.push(state);
// [ts] }
// [ts] clients: () => {
// [ts] return [_._priv_client, ...Array.from(_._priv_secondaryClients)];
// [ts] }
// [ts] registerSpeculativeSession: async (client) => {
// [ts] _._priv_secondaryClients.add(client);
// [ts] client.once(CDPSessionEvent.Disconnected, () => {
// [ts] _._priv_secondaryClients.delete(client);
// [ts] });
// We don't await here because we want to register all state changes before
// the target is unpaused.
// [ts] void joinAll(_._priv_states.map(s => { // migrated: Promise.all -> joinAll
// [ts] return s.sync().catch(err => {
// [ts] return _._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
// [ts] });
// [ts] }));
// [ts] }
// [ts] get javascriptEnabled() {
// [ts] return _._priv_javascriptEnabledState.state.javaScriptEnabled;
// [ts] }
// [ts] emulateViewport: async (viewport) => {
// [ts] const currentState = _._priv_viewportState.state;
// [ts] if (!viewport && !currentState.active) {
// [ts] return false;
// [ts] }
// [ts] await _._priv_viewportState.setState(viewport ? {
// [ts] viewport,
// [ts] active: true,
// [ts] } : {
// [ts] active: false,
// [ts] });
// [ts] const mobile = viewport?.isMobile || false;
// [ts] const hasTouch = viewport?.hasTouch || false;
// [ts] const reloadNeeded = _._priv_emulatingMobile != mobile || _._priv_hasTouch != hasTouch;
// [ts] _._priv_emulatingMobile = mobile;
// [ts] _._priv_hasTouch = hasTouch;
// [ts] return reloadNeeded;
// [ts] }
// [ts] get _priv_applyViewport() { return _private_applyViewport_descriptor.value; }
// [ts] emulateIdleState: async (overrides) => {
// [ts] await _._priv_idleOverridesState.setState({
// [ts] active: true,
// [ts] overrides,
// [ts] });
// [ts] }
// [ts] get _priv_emulateIdleState() { return _private_emulateIdleState_descriptor.value; }
// [ts] get _priv_emulateTimezone() { return _private_emulateTimezone_descriptor.value; }
// [ts] emulateTimezone: async (timezoneId) => {
// [ts] await _._priv_timezoneState.setState({
// [ts] timezoneId,
// [ts] active: true,
// [ts] });
// [ts] }
// [ts] get _priv_emulateLocale() { return _private_emulateLocale_descriptor.value; }
// [ts] emulateLocale: async (locale) => {
// [ts] await _._priv_localeState.setState({
// [ts] locale,
// [ts] active: true,
// [ts] });
// [ts] }
// [ts] get _priv_emulateVisionDeficiency() { return _private_emulateVisionDeficiency_descriptor.value; }
// [ts] emulateVisionDeficiency: async (type) => {
// [ts] const visionDeficiencies = Set.init([
// [ts] "none",
// [ts] "achromatopsia",
// [ts] "blurredVision",
// [ts] "deuteranopia",
// [ts] "protanopia",
// [ts] "reducedContrast",
// [ts] "tritanopia",
// [ts] ]);
// [ts] assert(!type || visionDeficiencies.has(type), `Unsupported vision deficiency: ${type}`);
// [ts] await _._priv_visionDeficiencyState.setState({
// [ts] active: true,
// [ts] visionDeficiency: type,
// [ts] });
// [ts] }
// [ts] get _priv_emulateCpuThrottling() { return _private_emulateCpuThrottling_descriptor.value; }
// [ts] emulateCPUThrottling: async (factor) => {
// [ts] assert(factor == null || factor >= 1, "Throttling rate should be greater or equal to 1");
// [ts] await _._priv_cpuThrottlingState.setState({
// [ts] active: true,
// [ts] factor: factor ?? null,
// [ts] });
// [ts] }
// [ts] get _priv_emulateMediaFeatures() { return _private_emulateMediaFeatures_descriptor.value; }
// [ts] emulateMediaFeatures: async (features) => {
// [ts] if (Array.isArray(features)) {
// [ts] for (const mediaFeature of features) {
// [ts] const name = mediaFeature.name;
// [ts] assert("^(?:prefers-(?:color-scheme|reduced-motion)|color-gamut)$".test(name), "Unsupported media feature: " + name);
// [ts] }
// [ts] }
// [ts] await _._priv_mediaFeaturesState.setState({
// [ts] active: true,
// [ts] mediaFeatures: features,
// [ts] });
// [ts] }
// [ts] get _priv_emulateMediaType() { return _private_emulateMediaType_descriptor.value; }
// [ts] emulateMediaType: async (type) => {
// [ts] assert(type == "screen" ||
// [ts] type == "print" ||
// [ts] (type ?? null) == null, "Unsupported media type: " + type);
// [ts] await _._priv_mediaTypeState.setState({
// [ts] type,
// [ts] active: true,
// [ts] });
// [ts] }
// [ts] get _priv_setGeolocation() { return _private_setGeolocation_descriptor.value; }
// [ts] setGeolocation: async (options) => {
// [ts] const { longitude, latitude, accuracy = 0 } = options;
// [ts] if (longitude < -180 || longitude > 180) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Invalid longitude "${longitude}": precondition -180 <= LONGITUDE <= 180 failed.`);)
// [ts] }
// [ts] if (latitude < -90 || latitude > 90) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Invalid latitude "${latitude}": precondition -90 <= LATITUDE <= 90 failed.`);)
// [ts] }
// [ts] if (accuracy < 0) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Invalid accuracy "${accuracy}": precondition 0 <= ACCURACY failed.`);)
// [ts] }
// [ts] await _._priv_geoLocationState.setState({
// [ts] active: true,
// [ts] geoLocation: {
// [ts] longitude,
// [ts] latitude,
// [ts] accuracy,
// [ts] },
// [ts] });
// [ts] }
// [ts] get _priv_setDefaultBackgroundColor() { return _private_setDefaultBackgroundColor_descriptor.value; }
// [ts] /**
// [ts] * Resets default white background
// [ts] */
// [ts] resetDefaultBackgroundColor: async () => {
// [ts] await _._priv_defaultBackgroundColorState.setState({
// [ts] active: true,
// [ts] color: null,
// [ts] });
// [ts] }
// [ts] /**
// [ts] * Hides default white background
// [ts] */
// [ts] setTransparentBackgroundColor: async () => {
// [ts] await _._priv_defaultBackgroundColorState.setState({
// [ts] active: true,
// [ts] color: { r: 0, g: 0, b: 0, a: 0 },
// [ts] });
// [ts] }
// [ts] get _priv_setJavaScriptEnabled() { return _private_setJavaScriptEnabled_descriptor.value; }
// [ts] setJavaScriptEnabled: async (enabled) => {
// [ts] await _._priv_javascriptEnabledState.setState({
// [ts] active: true,
// [ts] javaScriptEnabled: enabled,
// [ts] });
// [ts] }
// [ts] get _priv_emulateFocus() { return _private_emulateFocus_descriptor.value; }
// [ts] emulateFocus: async (enabled) => {
// [ts] await _._priv_focusState.setState({
// [ts] active: true,
// [ts] enabled,
// [ts] });
// [ts] }
// [ts] };
// [ts] })();

export { EmulatedState, EmulationManager };
