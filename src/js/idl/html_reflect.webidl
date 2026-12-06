// HTML & SVG Simple Classes & Reflected Attributes (Phase 1320B)

interface HTMLDivElement : HTMLElement {};
interface HTMLHeadingElement : HTMLElement {};
interface HTMLSpanElement : HTMLElement {};
interface HTMLParagraphElement : HTMLElement {};
interface HTMLUListElement : HTMLElement {};

interface HTMLOListElement : HTMLElement {
  [Reflect="start", ReflectDefault=1] attribute long start;
  [Reflect="reversed"] attribute boolean reversed;
  [Reflect="type"] attribute DOMString type;
};

interface HTMLDListElement : HTMLElement {};

interface HTMLLIElement : HTMLElement {
  [Reflect="value", ReflectDefault=0] attribute long value;
};

interface HTMLPreElement : HTMLElement {};
interface HTMLBRElement : HTMLElement {};
interface HTMLHRElement : HTMLElement {};
interface HTMLBodyElement : HTMLElement {};
interface HTMLFrameSetElement : HTMLElement {
  [Reflect="rows"] attribute DOMString rows;
  [Reflect="cols"] attribute DOMString cols;
};
interface HTMLHeadElement : HTMLElement {};
interface HTMLHtmlElement : HTMLElement {};
interface HTMLTitleElement : HTMLElement {};
interface HTMLMetaElement : HTMLElement {};
interface HTMLTableElement : HTMLElement {};
interface HTMLTableRowElement : HTMLElement {};
interface HTMLTableCellElement : HTMLElement {};
interface HTMLTableSectionElement : HTMLElement {};
interface HTMLOutputElement : HTMLElement {};
interface HTMLProgressElement : HTMLElement {};
interface HTMLMeterElement : HTMLElement {};

interface HTMLMarqueeElement : HTMLElement {
  [Reflect="behavior"] attribute DOMString behavior;
  [Reflect="bgcolor"] attribute DOMString bgColor;
  [Reflect="direction"] attribute DOMString direction;
  [Reflect="height"] attribute DOMString height;
  [Reflect="width"] attribute DOMString width;
  [Reflect="truespeed"] attribute boolean trueSpeed;
  [Reflect="hspace", ReflectDefault=0] attribute unsigned long hspace;
  [Reflect="vspace", ReflectDefault=0] attribute unsigned long vspace;
  [Reflect="loop", ReflectDefault=-1] attribute long loop;
  [Reflect="scrollamount", ReflectDefault=6] attribute unsigned long scrollAmount;
  [Reflect="scrolldelay", ReflectDefault=85] attribute unsigned long scrollDelay;
};

interface HTMLTimeElement : HTMLElement {
  [Reflect="datetime"] attribute DOMString dateTime;
};

interface HTMLQuoteElement : HTMLElement {};
interface HTMLModElement : HTMLElement {};

interface HTMLParamElement : HTMLElement {
  [Reflect="name"] attribute DOMString name;
  [Reflect="value"] attribute DOMString value;
};

interface HTMLFontElement : HTMLElement {
  [Reflect="color"] attribute DOMString color;
  [Reflect="face"] attribute DOMString face;
  [Reflect="size"] attribute DOMString size;
};

interface HTMLAreaElement : HTMLElement {
  [Reflect="alt"] attribute DOMString alt;
  [Reflect="coords"] attribute DOMString coords;
  [Reflect="shape"] attribute DOMString shape;
  [Reflect="target"] attribute DOMString target;
  [Reflect="download"] attribute DOMString download;
  [Reflect="rel"] attribute DOMString rel;
};

interface HTMLBaseElement : HTMLElement {
  [Reflect="target"] attribute DOMString target;
};

interface HTMLSourceElement : HTMLElement {
  [Reflect="srcset"] attribute DOMString srcset;
  [Reflect="type"] attribute DOMString type;
  [Reflect="media"] attribute DOMString media;
  [Reflect="sizes"] attribute DOMString sizes;
  [Reflect="width", ReflectDefault=0] attribute unsigned long width;
  [Reflect="height", ReflectDefault=0] attribute unsigned long height;
};

interface HTMLEmbedElement : HTMLElement {
  [Reflect="type"] attribute DOMString type;
  [Reflect="width"] attribute DOMString width;
  [Reflect="height"] attribute DOMString height;
  [Reflect="align"] attribute DOMString align;
  [Reflect="name"] attribute DOMString name;
};

interface HTMLFrameElement : HTMLElement {
  [Reflect="name"] attribute DOMString name;
  [Reflect="scrolling"] attribute DOMString scrolling;
  [Reflect="frameborder"] attribute DOMString frameBorder;
  [Reflect="marginheight"] attribute DOMString marginHeight;
  [Reflect="marginwidth"] attribute DOMString marginWidth;
  [Reflect="longdesc"] attribute DOMString longDesc;
  [Reflect="noresize"] attribute boolean noResize;
};

interface HTMLTemplateElement : HTMLElement {
  [Reflect="shadowrootdelegatesfocus"] attribute boolean shadowRootDelegatesFocus;
  [Reflect="shadowrootclonable"] attribute boolean shadowRootClonable;
  [Reflect="shadowrootserializable"] attribute boolean shadowRootSerializable;
};

interface HTMLDetailsElement : HTMLElement {
  [Reflect="open"] attribute boolean open;
  [Reflect="name"] attribute DOMString name;
};

interface SVGGraphicsElement : SVGElement {};
interface SVGGeometryElement : SVGGraphicsElement {};
interface SVGSVGElement : SVGGraphicsElement {};
interface SVGGElement : SVGGraphicsElement {};
interface SVGDefsElement : SVGGraphicsElement {};
interface SVGSymbolElement : SVGGraphicsElement {};
interface SVGAElement : SVGGraphicsElement {};
interface SVGUseElement : SVGGraphicsElement {};
interface SVGSwitchElement : SVGGraphicsElement {};
interface SVGForeignObjectElement : SVGGraphicsElement {};
interface SVGImageElement : SVGGraphicsElement {};

interface SVGPathElement : SVGGeometryElement {};
interface SVGRectElement : SVGGeometryElement {};
interface SVGCircleElement : SVGGeometryElement {};
interface SVGEllipseElement : SVGGeometryElement {};
interface SVGLineElement : SVGGeometryElement {};
interface SVGPolylineElement : SVGGeometryElement {};
interface SVGPolygonElement : SVGGeometryElement {};

interface SVGTextContentElement : SVGGraphicsElement {
  const unsigned short LENGTHADJUST_UNKNOWN = 0;
  const unsigned short LENGTHADJUST_SPACING = 1;
  const unsigned short LENGTHADJUST_SPACINGANDGLYPHS = 2;
};

interface SVGTextPositioningElement : SVGTextContentElement {};
interface SVGTextElement : SVGTextPositioningElement {};
interface SVGTSpanElement : SVGTextPositioningElement {};

interface SVGTextPathElement : SVGTextContentElement {
  const unsigned short TEXTPATH_METHODTYPE_UNKNOWN = 0;
  const unsigned short TEXTPATH_METHODTYPE_ALIGN = 1;
  const unsigned short TEXTPATH_METHODTYPE_STRETCH = 2;
  const unsigned short TEXTPATH_SPACINGTYPE_UNKNOWN = 0;
  const unsigned short TEXTPATH_SPACINGTYPE_AUTO = 1;
  const unsigned short TEXTPATH_SPACINGTYPE_EXACT = 2;
};

interface SVGGradientElement : SVGElement {
  const unsigned short SVG_SPREADMETHOD_UNKNOWN = 0;
  const unsigned short SVG_SPREADMETHOD_PAD = 1;
  const unsigned short SVG_SPREADMETHOD_REFLECT = 2;
  const unsigned short SVG_SPREADMETHOD_REPEAT = 3;
};

interface SVGLinearGradientElement : SVGGradientElement {};
interface SVGRadialGradientElement : SVGGradientElement {};
interface SVGStopElement : SVGElement {};
interface SVGClipPathElement : SVGElement {};
interface SVGMaskElement : SVGElement {};

interface SVGMarkerElement : SVGElement {
  const unsigned short SVG_MARKERUNITS_UNKNOWN = 0;
  const unsigned short SVG_MARKERUNITS_USERSPACEONUSE = 1;
  const unsigned short SVG_MARKERUNITS_STROKEWIDTH = 2;
  const unsigned short SVG_MARKER_ORIENT_UNKNOWN = 0;
  const unsigned short SVG_MARKER_ORIENT_AUTO = 1;
  const unsigned short SVG_MARKER_ORIENT_ANGLE = 2;
};

interface SVGPatternElement : SVGElement {};
interface SVGViewElement : SVGElement {};
interface SVGTitleElement : SVGElement {};
interface SVGDescElement : SVGElement {};
interface SVGMetadataElement : SVGElement {};
interface SVGFilterElement : SVGElement {};

interface SVGFEBlendElement : SVGElement {
  const unsigned short SVG_FEBLEND_MODE_UNKNOWN = 0;
  const unsigned short SVG_FEBLEND_MODE_NORMAL = 1;
  const unsigned short SVG_FEBLEND_MODE_MULTIPLY = 2;
  const unsigned short SVG_FEBLEND_MODE_SCREEN = 3;
  const unsigned short SVG_FEBLEND_MODE_DARKEN = 4;
  const unsigned short SVG_FEBLEND_MODE_LIGHTEN = 5;
  const unsigned short SVG_FEBLEND_MODE_OVERLAY = 6;
  const unsigned short SVG_FEBLEND_MODE_COLOR_DODGE = 7;
  const unsigned short SVG_FEBLEND_MODE_COLOR_BURN = 8;
  const unsigned short SVG_FEBLEND_MODE_HARD_LIGHT = 9;
  const unsigned short SVG_FEBLEND_MODE_SOFT_LIGHT = 10;
  const unsigned short SVG_FEBLEND_MODE_DIFFERENCE = 11;
  const unsigned short SVG_FEBLEND_MODE_EXCLUSION = 12;
  const unsigned short SVG_FEBLEND_MODE_HUE = 13;
  const unsigned short SVG_FEBLEND_MODE_SATURATION = 14;
  const unsigned short SVG_FEBLEND_MODE_COLOR = 15;
  const unsigned short SVG_FEBLEND_MODE_LUMINOSITY = 16;
};

interface SVGFEColorMatrixElement : SVGElement {};
interface SVGFEComponentTransferElement : SVGElement {};
interface SVGFECompositeElement : SVGElement {};
interface SVGFEConvolveMatrixElement : SVGElement {};
interface SVGFEDiffuseLightingElement : SVGElement {};
interface SVGFEDisplacementMapElement : SVGElement {};
interface SVGFEDistantLightElement : SVGElement {};
interface SVGFEDropShadowElement : SVGElement {};
interface SVGFEFloodElement : SVGElement {};
interface SVGFEFuncAElement : SVGElement {};
interface SVGFEFuncBElement : SVGElement {};
interface SVGFEFuncGElement : SVGElement {};
interface SVGFEFuncRElement : SVGElement {};
interface SVGFEGaussianBlurElement : SVGElement {};
interface SVGFEImageElement : SVGElement {};
interface SVGFEMergeElement : SVGElement {};
interface SVGFEMergeNodeElement : SVGElement {};
interface SVGFEMorphologyElement : SVGElement {};
interface SVGFEOffsetElement : SVGElement {};
interface SVGFEPointLightElement : SVGElement {};
interface SVGFESpecularLightingElement : SVGElement {};
interface SVGFESpotLightElement : SVGElement {};
interface SVGFETileElement : SVGElement {};
interface SVGFETurbulenceElement : SVGElement {};
