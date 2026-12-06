// src/js/shim/collections.js — thin bridge to CP native collections_node_impl.cp & window_page_ops_impl.cp
const makeHtmlCollection = global.__capsurf_makeHtmlCollection;
const makeHtmlOptionsCollection = global.__capsurf_makeHtmlOptionsCollection;
const makeHtmlAllCollection = global.__capsurf_makeHtmlAllCollection;
const makeLiveNodeList = global.__capsurf_makeLiveNodeList;
function getSelectOptionsCollection(select) { return globalThis.__capsurf_getSelectOptionsCollection(select); }
function getElementChildren(parent) { return globalThis.__capsurf_getElementChildren(parent); }
function getElementChildrenCollection(element) { return globalThis.__capsurf_getElementChildrenCollection(element); }
