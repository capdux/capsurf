// Core DOM Events & Exception WebIDL (Pilot for WebIDL -> QuickJS-CP Code Generator)

interface DOMException {
  constructor(optional DOMString message = "", optional DOMString name = "Error");
  readonly attribute DOMString name;
  readonly attribute DOMString message;
  readonly attribute unsigned short code;
};

dictionary EventInit {
  boolean bubbles = false;
  boolean cancelable = false;
  boolean composed = false;
};

interface Event {
  constructor(DOMString type, optional EventInit eventInitDict = {});
  readonly attribute DOMString type;
  readonly attribute boolean bubbles;
  readonly attribute boolean cancelable;
  readonly attribute boolean composed;
  readonly attribute boolean defaultPrevented;
  readonly attribute boolean isTrusted;
  readonly attribute double timeStamp;
  undefined stopPropagation();
  undefined stopImmediatePropagation();
  undefined preventDefault();
};

dictionary CustomEventInit : EventInit {
  any detail = null;
};

interface CustomEvent : Event {
  constructor(DOMString type, optional CustomEventInit eventInitDict = {});
  readonly attribute any detail;
};

dictionary EventListenerOptions {
  boolean capture = false;
};

dictionary AddEventListenerOptions : EventListenerOptions {
  boolean passive;
  boolean once = false;
};

interface EventTarget {
  constructor();
  undefined addEventListener(DOMString type, any callback, optional any options = {});
  undefined removeEventListener(DOMString type, any callback, optional any options = {});
  boolean dispatchEvent(Event event);
};
