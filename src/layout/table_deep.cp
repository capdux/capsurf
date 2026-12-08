// Source: 1:1 port from _ref/moli/moli-layout/src/{table,table/block,table/columns/*,table/collapsed_borders}.rs | Synced: 2026-12-04
// Pure CP CSS Tables Module Level 3 & CSS 2.1 §17 deep table layout engine:
// 1. Visual row-group reordering (first thead -> bodies in document order -> first tfoot)
//    and per-row-group slot grid placement (rowspan strictly clipped to row-group boundary).
// 2. CSS Tables 3 four-guess automatic column distribution & four-tier priority colspan
//    distribution, percentage normalization, fixed table layout, and caption-coupled width.
// 3. Row height distribution with 1/64 CSS px deterministic shares, nested rowspan sorting,
//    section height distribution, and shared row baseline / vertical-align offset solver.
// 4. Six-layer collapsed border grid solver (table -> colgroup -> col -> rowgroup -> row -> cell)
//    with spanned-cell interior suppression, half-width struts, and joint-adjusted segments.
// 5. Complete caption layout, structural track geometry, and unified `layoutDeepTable` entry.

import * as stylo from "cap:css/stylo";
import { LayoutRect, EdgeSizes } from "./layout_model.cp";
import {
    TableBorderEdge,
    resolveCollapsedBorderConflict,
    BORDER_ORIGIN_TABLE,
    BORDER_ORIGIN_COL_GROUP,
    BORDER_ORIGIN_COL,
    BORDER_ORIGIN_ROW_GROUP,
    BORDER_ORIGIN_ROW,
    BORDER_ORIGIN_CELL,
} from "./table_layout.cp";

// ============================================================================
// Constants
// ============================================================================

/// Finite stand-in for an unbounded CSS table inline-size contribution.
/// Blink uses the same one-million CSS pixel ceiling for percentage-dependent
/// fixed tables and for percentage column systems that have no finite maximum.
pub const TABLE_MAX_INLINE_SIZE: f32 = 1_000_000.0;

/// Blink 26.6 fixed-point LayoutUnit subpixels per CSS pixel (1/64 px).
pub const LAYOUT_SUBPIXELS_PER_CSS_PIXEL: f64 = 64.0;

/// Upper bound on colspan/rowspan values to prevent pathological allocations.
pub const MAX_DEEP_TABLE_SPAN: u32 = 1024;

/// Default black RGBA border color matching CSS initial `currentColor`.
const TD_DEFAULT_BORDER_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 255 };

// ============================================================================
// Core Enumerations
// ============================================================================

/// CSS 2.1 §17.2 table row-group role controlling visual section order.
/// First `HeaderGroup` is placed at the top, all `RowGroup`s (and any extra
/// header/footer groups) follow in document order, and first `FooterGroup`
/// is placed at the bottom.
pub enum TableRowGroupKind {
    HeaderGroup,
    RowGroup,
    FooterGroup,

    fn isHeader(): bool {
        return _ == .HeaderGroup;
    }

    fn isFooter(): bool {
        return _ == .FooterGroup;
    }

    fn isBody(): bool {
        return _ == .RowGroup;
    }
}

/// CSS `caption-side` placement for table caption boxes.
pub enum TableCaptionSide {
    Top,
    Bottom,

    fn isTop(): bool {
        return _ == .Top;
    }

    fn isBottom(): bool {
        return _ == .Bottom;
    }
}

/// Authored inline-size specification kind for a `<col>`, `<colgroup>`, or cell.
pub enum TableWidthKind {
    Auto,
    Px,
    Percent,

    fn isAuto(): bool {
        return _ == .Auto;
    }

    fn isPx(): bool {
        return _ == .Px;
    }

    fn isPercent(): bool {
        return _ == .Percent;
    }
}

/// CSS `vertical-align` alignment mode for a table cell's content box.
pub enum CellVerticalAlign {
    Top,
    Middle,
    Bottom,
    Baseline,

    fn isBaseline(): bool {
        return _ == .Baseline;
    }
}

/// Cell rows consulted while collecting authored table column constraints.
/// CSS fixed layout is defined by columns and the first visual row. Automatic
/// layout instead combines cells from every row.
pub enum TableLayoutMode {
    Fixed,
    Automatic,

    fn isFixed(): bool {
        return _ == .Fixed;
    }

    fn isAutomatic(): bool {
        return _ == .Automatic;
    }
}

/// Whether excess inline size came from a definite table constraint or from
/// an intrinsic colspan contribution.
/// The distinction only matters above the maximum guess: a definite table may
/// grow constrained columns, while an unconstrained intrinsic contribution
/// must leave their authored maximum intact.
pub enum AutomaticTableSizingTarget {
    Constrained,
    Intrinsic,

    fn growsConstrainedColumns(): bool {
        return _ == .Constrained;
    }
}

/// CSS Tables 3 automatic column classification.
pub enum AutomaticColumnClass {
    Percentage,
    Constrained,
    Automatic,
}

/// CSS Tables 3 width-distribution phase between the four guesses.
pub enum DistributionPhase {
    Minimum,
    Percentage,
    Specified,
    Maximum,
    AboveMaximum,
}

/// Growth rule applied during a CSS Tables 3 distribution phase.
pub enum GrowthRuleKind {
    PercentageTowardResolved,
    ConstrainedTowardMaximum,
    AutomaticTowardMaximum,
    AutomaticAboveMaximum,
    ConstrainedAboveMaximum,
    PercentageAboveMaximum,
}

/// State of one slot in the collapsed border conflict grid.
pub enum CollapsedEdgeSlotState {
    Empty,
    DoNotFill,
    Winner,
}

// ============================================================================
// Public Input Specifications
// ============================================================================

/// Input specification for a `<col>` or `<colgroup>` track element.
/// Supports explicit `span`, pixel or percentage width, column-group identity,
/// and both column-level and column-group-level borders for 6-layer resolution.
pub struct TableColSpec {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    col_group_id: u32? = null,
    span: u32 = 1,
    width_kind: TableWidthKind = .Auto,
    width_value: f32 = 0.0,
    group_width_kind: TableWidthKind = .Auto,
    group_width_value: f32 = 0.0,
    is_colgroup: bool = false,
    visibility_collapse: bool = false,
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},
    group_border_top: TableBorderEdge = TableBorderEdge{},
    group_border_right: TableBorderEdge = TableBorderEdge{},
    group_border_bottom: TableBorderEdge = TableBorderEdge{},
    group_border_left: TableBorderEdge = TableBorderEdge{},

    fn effectiveSpan(): u32 {
        return tdClampSpan(_.span);
    }

    fn resolvedPxWidth(): f32? {
        if (_.width_kind == .Px) {
            return tdSanitizeNonNegative(_.width_value);
        }
        if (_.group_width_kind == .Px) {
            return tdSanitizeNonNegative(_.group_width_value);
        }
        return null;
    }

    fn resolvedPercentWidth(): f32? {
        if (_.width_kind == .Percent) {
            return tdNormalizePercentRatio(_.width_value);
        }
        if (_.group_width_kind == .Percent) {
            return tdNormalizePercentRatio(_.group_width_value);
        }
        return null;
    }
}

/// Input specification for a `<caption>` box (`caption-side: top | bottom`).
/// Captions participate in table width coupling (`table_w = max(grid_min_w, caption_min_w)`)
/// and are stacked above or below the table grid box.
pub struct TableCaptionSpec {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    side: TableCaptionSide = .Top,
    min_width: f32 = 0.0,
    max_width: f32 = 0.0,
    preferred_height: f32 = 0.0,
    margin: EdgeSizes = EdgeSizes{},
    padding: EdgeSizes = EdgeSizes{},
    border: EdgeSizes = EdgeSizes{},

    fn outerMinWidth(): f32 {
        const inner = tdSanitizeNonNegative(_.min_width);
        const h_margin = tdSanitizeNonNegative(_.margin.left) + tdSanitizeNonNegative(_.margin.right);
        const h_pad = tdSanitizeNonNegative(_.padding.left) + tdSanitizeNonNegative(_.padding.right);
        const h_border = tdSanitizeNonNegative(_.border.left) + tdSanitizeNonNegative(_.border.right);
        return inner + h_margin + h_pad + h_border;
    }

    fn outerMaxWidth(): f32 {
        const inner = tdMaxF32(tdSanitizeNonNegative(_.max_width), tdSanitizeNonNegative(_.min_width));
        const h_margin = tdSanitizeNonNegative(_.margin.left) + tdSanitizeNonNegative(_.margin.right);
        const h_pad = tdSanitizeNonNegative(_.padding.left) + tdSanitizeNonNegative(_.padding.right);
        const h_border = tdSanitizeNonNegative(_.border.left) + tdSanitizeNonNegative(_.border.right);
        return inner + h_margin + h_pad + h_border;
    }

    fn outerHeight(): f32 {
        const inner = tdSanitizeNonNegative(_.preferred_height);
        const v_pad = tdSanitizeNonNegative(_.padding.top) + tdSanitizeNonNegative(_.padding.bottom);
        const v_border = tdSanitizeNonNegative(_.border.top) + tdSanitizeNonNegative(_.border.bottom);
        return inner + v_pad + v_border;
    }
}

/// Input specification for one table cell in `DeepTableRowSpec`.
/// Carries authored sizing, intrinsic min/max widths, vertical alignment,
/// first-line baseline metric, empty-cell state, row-group index, and 4 borders.
pub struct DeepTableCellSpec {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    colspan: u32 = 1,
    rowspan: u32 = 1,
    min_width: f32 = 0.0,
    max_width: f32 = 0.0,
    width_kind: TableWidthKind = .Auto,
    width_value: f32 = 0.0,
    border_padding_inline: f32 = 0.0,
    border_padding_block: f32 = 0.0,
    min_height: f32 = 0.0,
    natural_height: f32 = 0.0,
    fixed_height: f32? = null,
    percent_height: f32? = null,
    vertical_align: CellVerticalAlign = .Baseline,
    baseline: f32? = null,
    baseline_is_stable: bool = true,
    empty_cells_hide: bool = false,
    is_empty: bool = false,
    row_group_idx: u32 = 0,
    is_border_box: bool = false,
    padding: EdgeSizes = EdgeSizes{},
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},
    relative: TableRelativeInsets = TableRelativeInsets{},

    fn effectiveColspan(): u32 {
        return tdClampSpan(_.colspan);
    }

    fn effectiveInlineInsets(collapsed_strut: EdgeSizes, border_collapse: bool): f32 {
        if (_.border_padding_inline > 0.0) {
            return tdSanitizeNonNegative(_.border_padding_inline);
        }
        const pad_h = tdSanitizeNonNegative(_.padding.left) + tdSanitizeNonNegative(_.padding.right);
        if (border_collapse) {
            return pad_h + tdSanitizeNonNegative(collapsed_strut.left) + tdSanitizeNonNegative(collapsed_strut.right);
        }
        return pad_h + _.border_left.effectiveWidth() + _.border_right.effectiveWidth();
    }

    fn effectiveBlockInsets(collapsed_strut: EdgeSizes, border_collapse: bool): f32 {
        if (_.border_padding_block > 0.0) {
            return tdSanitizeNonNegative(_.border_padding_block);
        }
        const pad_v = tdSanitizeNonNegative(_.padding.top) + tdSanitizeNonNegative(_.padding.bottom);
        if (border_collapse) {
            return pad_v + tdSanitizeNonNegative(collapsed_strut.top) + tdSanitizeNonNegative(collapsed_strut.bottom);
        }
        return pad_v + _.border_top.effectiveWidth() + _.border_bottom.effectiveWidth();
    }

    fn outerFixedHeight(block_insets: f32): f32? {
        if (fh := _.fixed_height) {
            const raw = tdSanitizeNonNegative(fh);
            if (_.is_border_box) {
                return tdMaxF32(raw, block_insets);
            }
            return raw + block_insets;
        }
        return null;
    }

    fn effectiveNaturalHeight(block_insets: f32): f32 {
        const nat = tdSanitizeNonNegative(_.natural_height);
        const min_h = tdSanitizeNonNegative(_.min_height);
        const base = tdMaxF32(nat, min_h);
        return tdMaxF32(base, block_insets);
    }
}

pub struct TableRelativeOffset {
    x: f32 = 0.0,
    y: f32 = 0.0,
}

pub struct TableRelativeInset {
    value: f32 = 0.0,
    is_percent: bool = false,
    is_set: bool = false,

    static fn px(v: f32): TableRelativeInset {
        return TableRelativeInset{ value: v, is_percent: false, is_set: true };
    }

    static fn percent(v: f32): TableRelativeInset {
        return TableRelativeInset{ value: v, is_percent: true, is_set: true };
    }

    fn resolve(basis: f32, basis_definite: bool): f32? {
        if (!_.is_set) return null;
        if (!std.math.isFinite(_.value)) return null;
        if (_.is_percent) {
            if (!basis_definite) return null;
            return basis * (_.value / 100.0);
        }
        return _.value;
    }
}

pub struct TableRelativeInsets {
    is_relative: bool = false,
    top: TableRelativeInset = TableRelativeInset{},
    right: TableRelativeInset = TableRelativeInset{},
    bottom: TableRelativeInset = TableRelativeInset{},
    left: TableRelativeInset = TableRelativeInset{},

    fn resolveOffset(cb_width: f32, cb_height: f32, cb_height_definite: bool, rtl: bool): TableRelativeOffset {
        if (!_.is_relative) return TableRelativeOffset{};
        let dx: f32 = 0.0;
        if (rtl) {
            if (r := _.right.resolve(cb_width, true)) {
                dx = -r;
            } else if (l := _.left.resolve(cb_width, true)) {
                dx = l;
            }
        } else {
            if (l := _.left.resolve(cb_width, true)) {
                dx = l;
            } else if (r := _.right.resolve(cb_width, true)) {
                dx = -r;
            }
        }
        let dy: f32 = 0.0;
        if (t := _.top.resolve(cb_height, cb_height_definite)) {
            dy = t;
        } else if (b := _.bottom.resolve(cb_height, cb_height_definite)) {
            dy = -b;
        }
        return TableRelativeOffset{ x: dx, y: dy };
    }
}

/// Input specification for one table row (`<tr>`), carrying its row-group role,
/// group identity, optional row/group heights, row/group borders, and cells.
pub struct DeepTableRowSpec {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    group_kind: TableRowGroupKind = .RowGroup,
    group_id: u32 = 0,
    group_fixed_height: f32? = null,
    group_percent_height: f32? = null,
    group_border_top: TableBorderEdge = TableBorderEdge{},
    group_border_right: TableBorderEdge = TableBorderEdge{},
    group_border_bottom: TableBorderEdge = TableBorderEdge{},
    group_border_left: TableBorderEdge = TableBorderEdge{},
    group_relative: TableRelativeInsets = TableRelativeInsets{},
    fixed_height: f32? = null,
    percent_height: f32? = null,
    visibility_collapse: bool = false,
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},
    relative: TableRelativeInsets = TableRelativeInsets{},
    cells: []const DeepTableCellSpec = [],
}

/// Configuration for a single deep CSS Tables 3 layout pass.
pub struct DeepTableConfig {
    available_width: f32 = 800.0,
    explicit_width: f32? = null,
    explicit_width_is_percent: bool = false,
    min_width: f32? = null,
    max_width: f32? = null,
    explicit_height: f32? = null,
    min_height: f32? = null,
    max_height: f32? = null,
    fixed_layout: bool = false,
    border_collapse: bool = false,
    border_spacing_x: f32 = 2.0,
    border_spacing_y: f32 = 2.0,
    is_border_box: bool = false,
    empty_cells_hide: bool = false,
    rtl: bool = false,
    padding: EdgeSizes = EdgeSizes{},
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},

    fn layoutMode(): TableLayoutMode {
        if (_.fixed_layout) {
            return .Fixed;
        }
        return .Automatic;
    }

    fn effectiveSpacingX(): f32 {
        if (_.border_collapse) {
            return 0.0;
        }
        return tdSanitizeNonNegative(_.border_spacing_x);
    }

    fn effectiveSpacingY(): f32 {
        if (_.border_collapse) {
            return 0.0;
        }
        return tdSanitizeNonNegative(_.border_spacing_y);
    }

    fn tablePaddingInline(): f32 {
        if (_.border_collapse) {
            // In collapsed-border model, table padding is ignored per CSS 2.1 §17.6.2.
            return 0.0;
        }
        return tdSanitizeNonNegative(_.padding.left) + tdSanitizeNonNegative(_.padding.right);
    }

    fn tablePaddingBlock(): f32 {
        if (_.border_collapse) {
            return 0.0;
        }
        return tdSanitizeNonNegative(_.padding.top) + tdSanitizeNonNegative(_.padding.bottom);
    }

    fn separateBorderInsets(): EdgeSizes {
        if (_.border_collapse) {
            return EdgeSizes.zero();
        }
        return EdgeSizes{
            top: _.border_top.effectiveWidth(),
            right: _.border_right.effectiveWidth(),
            bottom: _.border_bottom.effectiveWidth(),
            left: _.border_left.effectiveWidth(),
        };
    }
}

// ============================================================================
// Public Output Structures
// ============================================================================

/// Resolved column track constraint participating in CSS Tables 3 sizing.
pub struct ColumnTrackConstraint {
    min_w: f32 = 0.0,
    max_w: f32 = 0.0,
    has_min: bool = false,
    has_max: bool = false,
    percent: f32? = null,
    percent_border_padding: f32 = 0.0,
    is_fixed: bool = false,
    col_group_width: f32? = null,
    col_group_percent: f32? = null,

    static fn auto(): ColumnTrackConstraint {
        return ColumnTrackConstraint{
            min_w: 0.0,
            max_w: 0.0,
            has_min: false,
            has_max: false,
            percent: null,
            percent_border_padding: 0.0,
            is_fixed: false,
            col_group_width: null,
            col_group_percent: null,
        };
    }

    static fn explicitAuto(): ColumnTrackConstraint {
        return ColumnTrackConstraint{
            min_w: 0.0,
            max_w: 0.0,
            has_min: true,
            has_max: false,
            percent: null,
            percent_border_padding: 0.0,
            is_fixed: false,
            col_group_width: null,
            col_group_percent: null,
        };
    }

    static fn length(value: f32): ColumnTrackConstraint {
        const clamped = tdSanitizeNonNegative(value);
        return ColumnTrackConstraint{
            min_w: 0.0,
            max_w: clamped,
            has_min: true,
            has_max: true,
            percent: null,
            percent_border_padding: 0.0,
            is_fixed: true,
            col_group_width: null,
            col_group_percent: null,
        };
    }

    static fn fromPercent(ratio: f32, border_padding: f32): ColumnTrackConstraint {
        return ColumnTrackConstraint{
            min_w: 0.0,
            max_w: 0.0,
            has_min: true,
            has_max: false,
            percent: tdNormalizePercentRatio(ratio),
            percent_border_padding: tdSanitizeNonNegative(border_padding),
            is_fixed: false,
            col_group_width: null,
            col_group_percent: null,
        };
    }

    fn minOrZero(): f32 {
        if (!_.has_min) {
            return 0.0;
        }
        return tdSanitizeNonNegative(_.min_w);
    }

    fn maxOrMin(): f32 {
        const floor = _.minOrZero();
        if (!_.has_max) {
            return floor;
        }
        return tdMaxF32(tdSanitizeNonNegative(_.max_w), floor);
    }

    fn resolvedPercent(assignable_inline_size: f32): f32? {
        if (p := _.percent) {
            const floor = _.minOrZero();
            const target = p * tdSanitizeNonNegative(assignable_inline_size) + tdSanitizeNonNegative(_.percent_border_padding);
            return tdMaxF32(floor, target);
        }
        return null;
    }

    fn fixedInlineSize(): f32? {
        if (_.is_fixed && _.percent == null) {
            if (_.has_max) {
                return tdSanitizeNonNegative(_.max_w);
            }
            return 0.0;
        }
        return null;
    }

    fn isZeroInlineSizeConstrained(): bool {
        if (v := _.fixedInlineSize()) {
            return v == 0.0;
        }
        return false;
    }

    fn receivesAutoDistribution(): bool {
        return _.percent == null && _.fixedInlineSize() == null;
    }

    fn fixedGridMinInlineSize(): f32 {
        const floor = _.minOrZero();
        if (fixed_sz := _.fixedInlineSize()) {
            return tdMaxF32(floor, fixed_sz);
        }
        return tdMaxF32(floor, tdSanitizeNonNegative(_.percent_border_padding));
    }

    fn classify(): AutomaticColumnClass {
        if (_.percent != null) {
            return .Percentage;
        }
        if (_.is_fixed) {
            return .Constrained;
        }
        return .Automatic;
    }

    /// Apply an aggregated single-column cell constraint.
    /// Authored `<col>`/`<colgroup>` measures win in fixed layout. Automatic
    /// layout combines them with cell measures from every row.
    fn encompassCell(*_, cell: CellInlineConstraint, mode: TableLayoutMode) {
        if (_.is_fixed && mode.isFixed()) {
            return;
        }
        const cell_min = tdSanitizeNonNegative(cell.min_w);
        const cell_max = tdMaxF32(tdSanitizeNonNegative(cell.max_w), cell_min);

        if (_.has_min) {
            _.min_w = tdMaxF32(_.min_w, cell_min);
        } else {
            _.min_w = cell_min;
            _.has_min = true;
        }

        if (_.has_max) {
            if (_.is_fixed) {
                const candidate = if (cell.is_constrained) cell_max else cell_min;
                _.max_w = tdMaxF32(_.max_w, candidate);
            } else {
                _.max_w = tdMaxF32(_.max_w, cell_max);
            }
        } else {
            _.max_w = cell_max;
            _.has_max = true;
        }

        _.max_w = tdMaxF32(_.max_w, _.min_w);

        if (cp := cell.percent) {
            let take_percent = true;
            if (ep := _.percent) {
                if (cp <= ep) {
                    take_percent = false;
                }
            }
            if (take_percent) {
                _.percent = cp;
                _.percent_border_padding = tdSanitizeNonNegative(cell.percent_border_padding);
            }
        }
        if (cell.is_constrained) {
            _.is_fixed = true;
        }
    }
}

/// Inline-size information contributed by one table cell before column merging.
pub struct CellInlineConstraint {
    min_w: f32 = 0.0,
    max_w: f32 = 0.0,
    percent: f32? = null,
    percent_border_padding: f32 = 0.0,
    is_constrained: bool = false,

    static fn auto(): CellInlineConstraint {
        return CellInlineConstraint{
            min_w: 0.0,
            max_w: 0.0,
            percent: null,
            percent_border_padding: 0.0,
            is_constrained: false,
        };
    }

    static fn length(value: f32): CellInlineConstraint {
        const clamped = tdSanitizeNonNegative(value);
        return CellInlineConstraint{
            min_w: 0.0,
            max_w: clamped,
            percent: null,
            percent_border_padding: 0.0,
            is_constrained: true,
        };
    }

    static fn fromPercent(ratio: f32, border_padding: f32): CellInlineConstraint {
        const bp = tdSanitizeNonNegative(border_padding);
        return CellInlineConstraint{
            min_w: 0.0,
            max_w: bp,
            percent: tdNormalizePercentRatio(ratio),
            percent_border_padding: bp,
            is_constrained: false,
        };
    }

    /// Merge another single-column cell before applying the aggregate to its
    /// column (Blink's `CellInlineConstraint::Encompass`).
    fn encompass(*_, other: CellInlineConstraint) {
        _.min_w = tdMaxF32(_.min_w, other.min_w);
        if (_.is_constrained == other.is_constrained) {
            _.max_w = tdMaxF32(_.max_w, other.max_w);
        } else if (_.is_constrained) {
            _.max_w = tdMaxF32(_.max_w, other.min_w);
        } else {
            _.max_w = tdMaxF32(_.min_w, other.max_w);
        }
        if (other.is_constrained) {
            _.is_constrained = true;
        }
        if (op := other.percent) {
            let take = true;
            if (sp := _.percent) {
                if (op <= sp) {
                    take = false;
                }
            }
            if (take) {
                _.percent = op;
                _.percent_border_padding = other.percent_border_padding;
            }
        }
    }
}

/// A cell inline-size constraint covering more than one column (`colspan > 1`).
pub struct CellSpanConstraint {
    start_col: usize = 0,
    span: usize = 1,
    cell: CellInlineConstraint = CellInlineConstraint{},
}

/// Intrinsic border-box inline limits for a table grid (`GRID_MIN` / `GRID_MAX`).
pub struct TableGridInlineMinMax {
    min_w: f32 = 0.0,
    max_w: f32 = 0.0,
}

/// Parent-facing min/max-content inline sizes of the complete table wrapper.
pub struct TableIntrinsicInlineSizes {
    min_content: f32 = 0.0,
    max_content: f32 = 0.0,

    static fn fromGrid(
        grid: TableGridInlineMinMax,
        mode: TableLayoutMode,
        has_percent_preferred_width: bool,
        caption_min_w: f32,
        caption_max_w: f32,
    ): TableIntrinsicInlineSizes {
        let max_c = grid.max_w;
        if (mode.isFixed() && has_percent_preferred_width) {
            max_c = TABLE_MAX_INLINE_SIZE;
        }
        const min_c = tdMaxF32(grid.min_w, tdSanitizeNonNegative(caption_min_w));
        const final_max = tdMaxF32(tdMaxF32(max_c, min_c), tdSanitizeNonNegative(caption_max_w));
        return TableIntrinsicInlineSizes{
            min_content: min_c,
            max_content: final_max,
        };
    }
}

/// Winning border edge stored in the collapsed border grid, retaining box order
/// for deterministic joint painting when width and style tie.
pub struct CollapsedWinningEdge {
    edge: TableBorderEdge = TableBorderEdge{},
    box_order: u32 = 0,

    fn canPaint(): bool {
        return _.edge.canPaint();
    }

    fn width(): f32 {
        return _.edge.effectiveWidth();
    }
}

/// One cell in the horizontal or vertical collapsed border grid.
pub struct CollapsedEdgeSlot {
    state: CollapsedEdgeSlotState = .Empty,
    winner: CollapsedWinningEdge = CollapsedWinningEdge{},

    static fn empty(): CollapsedEdgeSlot {
        return CollapsedEdgeSlot{
            state: .Empty,
            winner: CollapsedWinningEdge{},
        };
    }

    static fn doNotFill(): CollapsedEdgeSlot {
        return CollapsedEdgeSlot{
            state: .DoNotFill,
            winner: CollapsedWinningEdge{},
        };
    }

    static fn fromWinner(w: CollapsedWinningEdge): CollapsedEdgeSlot {
        return CollapsedEdgeSlot{
            state: .Winner,
            winner: w,
        };
    }

    fn getWinner(): CollapsedWinningEdge? {
        if (_.state == .Winner) {
            return _.winner;
        }
        return null;
    }
}

/// One joint-adjusted border segment ready for backend-neutral painting.
pub struct CollapsedBorderSegment {
    rect: LayoutRect = LayoutRect{},
    color: stylo.RgbaColor = TD_DEFAULT_BORDER_COLOR,
    style: stylo.BorderStyleKind = .None,
    horizontal: bool = true,
    width: f32 = 0.0,
}

/// Pass-owned 6-layer conflict grid for a `border-collapse: collapse` table.
/// Horizontal edges: `(rows + 1) x cols`.
/// Vertical edges: `rows x (cols + 1)`.
pub struct CollapsedBorderGrid {
    allocator: std.mem.Allocator,
    row_count: usize = 0,
    col_count: usize = 0,
    horizontal: std.ArrayListUnmanaged(CollapsedEdgeSlot) = std.ArrayListUnmanaged(CollapsedEdgeSlot).empty,
    vertical: std.ArrayListUnmanaged(CollapsedEdgeSlot) = std.ArrayListUnmanaged(CollapsedEdgeSlot).empty,
    segments: std.ArrayListUnmanaged(CollapsedBorderSegment) = std.ArrayListUnmanaged(CollapsedBorderSegment).empty,
    outer_half_widths: EdgeSizes = EdgeSizes{},

    static fn initEmpty(allocator: std.mem.Allocator): CollapsedBorderGrid {
        return CollapsedBorderGrid{
            allocator: allocator,
            row_count: 0,
            col_count: 0,
            horizontal: std.ArrayListUnmanaged(CollapsedEdgeSlot).empty,
            vertical: std.ArrayListUnmanaged(CollapsedEdgeSlot).empty,
            segments: std.ArrayListUnmanaged(CollapsedBorderSegment).empty,
            outer_half_widths: EdgeSizes.zero(),
        };
    }

    static fn init(allocator: std.mem.Allocator, row_count: usize, col_count: usize): CollapsedBorderGrid! {
        let grid = CollapsedBorderGrid.initEmpty(allocator);
        grid.row_count = row_count;
        grid.col_count = col_count;
        const h_len = (row_count + 1) * col_count;
        const v_len = row_count * (col_count + 1);
        grid.horizontal.ensureTotalCapacity(allocator, h_len)?;
        grid.vertical.ensureTotalCapacity(allocator, v_len)?;
        let i: usize = 0;
        while (i < h_len) : (i += 1) {
            grid.horizontal.appendAssumeCapacity(CollapsedEdgeSlot.empty());
        }
        let j: usize = 0;
        while (j < v_len) : (j += 1) {
            grid.vertical.appendAssumeCapacity(CollapsedEdgeSlot.empty());
        }
        return grid;
    }

    fn deinit(*_) {
        _.horizontal.deinit(_.allocator);
        _.vertical.deinit(_.allocator);
        _.segments.deinit(_.allocator);
    }

    fn horizontalIndex(row: usize, col: usize): usize? {
        if (row <= _.row_count && col < _.col_count) {
            return row * _.col_count + col;
        }
        return null;
    }

    fn verticalIndex(row: usize, col: usize): usize? {
        if (row < _.row_count && col <= _.col_count) {
            return row * (_.col_count + 1) + col;
        }
        return null;
    }

    fn horizontalEdgeSigned(row: isize, col: isize): CollapsedWinningEdge? {
        if (row < 0 || col < 0) {
            return null;
        }
        const r: usize = @intCast(row);
        const c: usize = @intCast(col);
        if (idx := _.horizontalIndex(r, c)) {
            return _.horizontal.items[idx].getWinner();
        }
        return null;
    }

    fn verticalEdgeSigned(row: isize, col: isize): CollapsedWinningEdge? {
        if (row < 0 || col < 0) {
            return null;
        }
        const r: usize = @intCast(row);
        const c: usize = @intCast(col);
        if (idx := _.verticalIndex(r, c)) {
            return _.vertical.items[idx].getWinner();
        }
        return null;
    }

    fn horizontalEdge(row: usize, col: usize): TableBorderEdge {
        if (idx := _.horizontalIndex(row, col)) {
            if (w := _.horizontal.items[idx].getWinner()) {
                return w.edge;
            }
        }
        return TableBorderEdge.none();
    }

    fn verticalEdge(row: usize, col: usize): TableBorderEdge {
        if (idx := _.verticalIndex(row, col)) {
            if (w := _.vertical.items[idx].getWinner()) {
                return w.edge;
            }
        }
        return TableBorderEdge.none();
    }

    /// Merge a box's 4 borders onto the perimeter of `[row, row+row_span) x [col, col+col_span)`.
    fn mergeBox(
        *_,
        row: usize,
        col: usize,
        row_span: usize,
        col_span: usize,
        top_edge: TableBorderEdge,
        right_edge: TableBorderEdge,
        bottom_edge: TableBorderEdge,
        left_edge: TableBorderEdge,
        origin_priority: u8,
        box_order: u32,
    ) {
        if (row_span == 0 || col_span == 0 || _.row_count == 0 || _.col_count == 0) {
            return;
        }
        let row_end = row + row_span;
        if (row_end > _.row_count) {
            row_end = _.row_count;
        }
        let col_end = col + col_span;
        if (col_end > _.col_count) {
            col_end = _.col_count;
        }
        if (row >= row_end || col >= col_end) {
            return;
        }

        if (top_edge.style != .None) {
            const src = tdPrepareWinningEdge(top_edge, origin_priority, box_order);
            let c = col;
            while (c < col_end) : (c += 1) {
                if (idx := _.horizontalIndex(row, c)) {
                    let slot = *_.horizontal.items[idx];
                    tdMergeEdgeSlot(slot, src);
                }
            }
        }
        if (bottom_edge.style != .None) {
            const src = tdPrepareWinningEdge(bottom_edge, origin_priority, box_order);
            let c = col;
            while (c < col_end) : (c += 1) {
                if (idx := _.horizontalIndex(row_end, c)) {
                    let slot = *_.horizontal.items[idx];
                    tdMergeEdgeSlot(slot, src);
                }
            }
        }
        if (left_edge.style != .None) {
            const src = tdPrepareWinningEdge(left_edge, origin_priority, box_order);
            let r = row;
            while (r < row_end) : (r += 1) {
                if (idx := _.verticalIndex(r, col)) {
                    let slot = *_.vertical.items[idx];
                    tdMergeEdgeSlot(slot, src);
                }
            }
        }
        if (right_edge.style != .None) {
            const src = tdPrepareWinningEdge(right_edge, origin_priority, box_order);
            let r = row;
            while (r < row_end) : (r += 1) {
                if (idx := _.verticalIndex(r, col_end)) {
                    let slot = *_.vertical.items[idx];
                    tdMergeEdgeSlot(slot, src);
                }
            }
        }
    }

    /// Suppress interior grid edges covered by a spanning cell so lower-priority
    /// row/column/table borders cannot bleed through the middle of a spanned cell.
    fn markSpannedCellInterior(*_, row: usize, col: usize, row_span: usize, col_span: usize) {
        let row_end = row + row_span;
        if (row_end > _.row_count) {
            row_end = _.row_count;
        }
        let col_end = col + col_span;
        if (col_end > _.col_count) {
            col_end = _.col_count;
        }
        let r = row;
        while (r < row_end) : (r += 1) {
            let c = col + 1;
            while (c < col_end) : (c += 1) {
                if (idx := _.verticalIndex(r, c)) {
                    if (_.vertical.items[idx].state == .Empty) {
                        _.vertical.items[idx] = CollapsedEdgeSlot.doNotFill();
                    }
                }
            }
        }
        let r2 = row + 1;
        while (r2 < row_end) : (r2 += 1) {
            let c2 = col;
            while (c2 < col_end) : (c2 += 1) {
                if (idx := _.horizontalIndex(r2, c2)) {
                    if (_.horizontal.items[idx].state == .Empty) {
                        _.horizontal.items[idx] = CollapsedEdgeSlot.doNotFill();
                    }
                }
            }
        }
    }

    /// Computes half-widths of the widest paintable border along each side of a
    /// grid sub-range `[row, row+row_span) x [col, col+col_span)`.
    fn rangeStrut(row: usize, col: usize, row_span: usize, col_span: usize): EdgeSizes {
        if (_.row_count == 0 || _.col_count == 0 || row_span == 0 || col_span == 0) {
            return EdgeSizes.zero();
        }
        let row_end = row + row_span;
        if (row_end > _.row_count) {
            row_end = _.row_count;
        }
        let col_end = col + col_span;
        if (col_end > _.col_count) {
            col_end = _.col_count;
        }
        let top_w: f32 = 0.0;
        let right_w: f32 = 0.0;
        let bottom_w: f32 = 0.0;
        let left_w: f32 = 0.0;

        let r = row;
        while (r < row_end) : (r += 1) {
            if (idx_l := _.verticalIndex(r, col)) {
                if (w := _.vertical.items[idx_l].getWinner()) {
                    left_w = tdMaxF32(left_w, w.width());
                }
            }
            if (idx_r := _.verticalIndex(r, col_end)) {
                if (w := _.vertical.items[idx_r].getWinner()) {
                    right_w = tdMaxF32(right_w, w.width());
                }
            }
        }
        let c = col;
        while (c < col_end) : (c += 1) {
            if (idx_t := _.horizontalIndex(row, c)) {
                if (w := _.horizontal.items[idx_t].getWinner()) {
                    top_w = tdMaxF32(top_w, w.width());
                }
            }
            if (idx_b := _.horizontalIndex(row_end, c)) {
                if (w := _.horizontal.items[idx_b].getWinner()) {
                    bottom_w = tdMaxF32(bottom_w, w.width());
                }
            }
        }
        return EdgeSizes{
            top: top_w * 0.5,
            right: right_w * 0.5,
            bottom: bottom_w * 0.5,
            left: left_w * 0.5,
        };
    }

    /// Computes outer half-widths for the entire table grid.
    fn tableStrut(): EdgeSizes {
        if (_.row_count == 0 || _.col_count == 0) {
            return EdgeSizes.zero();
        }
        return _.rangeStrut(0, 0, _.row_count, _.col_count);
    }

    /// Resolves the 4 winning edges for a cell covering `[row, row+row_span) x [col, col+col_span)`.
    fn resolveCellBorders(row: usize, col: usize, row_span: usize, col_span: usize): CellResolvedBorders {
        let top_e = TableBorderEdge.none();
        let right_e = TableBorderEdge.none();
        let bottom_e = TableBorderEdge.none();
        let left_e = TableBorderEdge.none();

        let row_end = row + row_span;
        if (row_end > _.row_count) {
            row_end = _.row_count;
        }
        let col_end = col + col_span;
        if (col_end > _.col_count) {
            col_end = _.col_count;
        }

        let c = col;
        while (c < col_end) : (c += 1) {
            top_e = resolveCollapsedBorderConflict(top_e, _.horizontalEdge(row, c));
            bottom_e = resolveCollapsedBorderConflict(bottom_e, _.horizontalEdge(row_end, c));
        }
        let r = row;
        while (r < row_end) : (r += 1) {
            left_e = resolveCollapsedBorderConflict(left_e, _.verticalEdge(r, col));
            right_e = resolveCollapsedBorderConflict(right_e, _.verticalEdge(r, col_end));
        }
        return CellResolvedBorders{
            top: top_e,
            right: right_e,
            bottom: bottom_e,
            left: left_e,
        };
    }

    /// Computes joint-adjusted paint segments from resolved grid line coordinates.
    /// `col_lines` has length `col_count + 1`; `row_lines` has length `row_count + 1`.
    fn setGeometry(*_, col_lines: []const f32, row_lines: []const f32)! {
        _.segments.clearRetainingCapacity();
        if (col_lines.len != _.col_count + 1 || row_lines.len != _.row_count + 1) {
            return;
        }

        // Blink stores vertical then horizontal edges at each grid intersection.
        let r: usize = 0;
        while (r <= _.row_count) : (r += 1) {
            let c: usize = 0;
            while (c <= _.col_count) : (c += 1) {
                if (r < _.row_count) {
                    if (edge := _.verticalEdgeSigned(@intCast(r), @intCast(c))) {
                        if (edge.canPaint()) {
                            const start_j = _.verticalJoint(r, c, true);
                            const end_j = _.verticalJoint(r, c, false);
                            let start_y = row_lines[r];
                            let end_y = row_lines[r + 1];
                            if (start_j.current_wins) {
                                start_y -= start_j.cross_width * 0.5;
                            } else {
                                start_y += start_j.cross_width * 0.5;
                            }
                            if (end_j.current_wins) {
                                end_y += end_j.cross_width * 0.5;
                            } else {
                                end_y -= end_j.cross_width * 0.5;
                            }
                            if (end_y > start_y) {
                                const w = edge.width();
                                _.segments.append(_.allocator, CollapsedBorderSegment{
                                    rect: LayoutRect.new(col_lines[c] - w * 0.5, start_y, w, end_y - start_y),
                                    color: edge.edge.color,
                                    style: edge.edge.style,
                                    horizontal: false,
                                    width: w,
                                })?;
                            }
                        }
                    }
                }
                if (c < _.col_count) {
                    if (edge := _.horizontalEdgeSigned(@intCast(r), @intCast(c))) {
                        if (edge.canPaint()) {
                            const start_j = _.horizontalJoint(r, c, true);
                            const end_j = _.horizontalJoint(r, c, false);
                            const dir: f32 = if (col_lines[c + 1] < col_lines[c]) -1.0 else 1.0;
                            let start_x = col_lines[c];
                            let end_x = col_lines[c + 1];
                            if (start_j.current_wins) {
                                start_x -= dir * start_j.cross_width * 0.5;
                            } else {
                                start_x += dir * start_j.cross_width * 0.5;
                            }
                            if (end_j.current_wins) {
                                end_x += dir * end_j.cross_width * 0.5;
                            } else {
                                end_x -= dir * end_j.cross_width * 0.5;
                            }
                            if ((end_x - start_x) * dir > 0.0) {
                                const w = edge.width();
                                const rx = tdMinF32(start_x, end_x);
                                const rw = @abs(end_x - start_x);
                                _.segments.append(_.allocator, CollapsedBorderSegment{
                                    rect: LayoutRect.new(rx, row_lines[r] - w * 0.5, rw, w),
                                    color: edge.edge.color,
                                    style: edge.edge.style,
                                    horizontal: true,
                                    width: w,
                                })?;
                            }
                        }
                    }
                }
            }
        }
    }

    fn horizontalJoint(row: usize, col: usize, is_start: bool): BorderJointInfo {
        const r_signed: isize = @intCast(row);
        const inter: isize = if (is_start) @intCast(col) else @intCast(col + 1);
        const before = _.horizontalEdgeSigned(r_signed, inter - 1);
        const after = _.horizontalEdgeSigned(r_signed, inter);
        const over = _.verticalEdgeSigned(r_signed - 1, inter);
        const under = _.verticalEdgeSigned(r_signed, inter);
        const inline_cmp = tdCompareForPaint(before, after);
        const block_cmp = tdCompareForPaint(over, under);
        const inline_win = if (inline_cmp == 1) before else after;
        const block_win = if (block_cmp == 1) over else under;
        const cross = tdCompareForPaint(inline_win, block_win);
        const current_wins = if (is_start) (cross != -1 && inline_cmp != 1) else (cross != -1 && inline_cmp != -1);
        let cross_w: f32 = 0.0;
        if (bw := block_win) {
            cross_w = bw.width();
        }
        return BorderJointInfo{
            cross_width: cross_w,
            current_wins: current_wins,
        };
    }

    fn verticalJoint(row: usize, col: usize, is_start: bool): BorderJointInfo {
        const inter_row: isize = if (is_start) @intCast(row) else @intCast(row + 1);
        const c_signed: isize = @intCast(col);
        const before = _.horizontalEdgeSigned(inter_row, c_signed - 1);
        const after = _.horizontalEdgeSigned(inter_row, c_signed);
        const over = _.verticalEdgeSigned(inter_row - 1, c_signed);
        const under = _.verticalEdgeSigned(inter_row, c_signed);
        const inline_cmp = tdCompareForPaint(before, after);
        const block_cmp = tdCompareForPaint(over, under);
        const inline_win = if (inline_cmp == 1) before else after;
        const block_win = if (block_cmp == 1) over else under;
        const cross = tdCompareForPaint(inline_win, block_win);
        const current_wins = if (is_start) (cross != 1 && block_cmp != 1) else (cross != 1 && block_cmp != -1);
        let cross_w: f32 = 0.0;
        if (iw := inline_win) {
            cross_w = iw.width();
        }
        return BorderJointInfo{
            cross_width: cross_w,
            current_wins: current_wins,
        };
    }
}

/// Pair returned by horizontal/vertical joint resolution.
pub struct BorderJointInfo {
    cross_width: f32 = 0.0,
    current_wins: bool = false,
}

/// Four final border edges resolved for a table cell.
pub struct CellResolvedBorders {
    top: TableBorderEdge = TableBorderEdge{},
    right: TableBorderEdge = TableBorderEdge{},
    bottom: TableBorderEdge = TableBorderEdge{},
    left: TableBorderEdge = TableBorderEdge{},
}

/// Resolved layout geometry, vertical alignment offset, and borders for one cell.
pub struct DeepTableCellLayout {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    visual_row: u32 = 0,
    source_row: u32 = 0,
    col: u32 = 0,
    colspan: u32 = 1,
    rowspan: u32 = 1,
    row_group_idx: u32 = 0,
    rect: LayoutRect = LayoutRect{},
    content_rect: LayoutRect = LayoutRect{},
    content_y_offset: f32 = 0.0,
    baseline: f32? = null,
    row_baseline: f32 = 0.0,
    vertical_align: CellVerticalAlign = .Baseline,
    is_hidden_empty: bool = false,
    resolved_top: TableBorderEdge = TableBorderEdge{},
    resolved_right: TableBorderEdge = TableBorderEdge{},
    resolved_bottom: TableBorderEdge = TableBorderEdge{},
    resolved_left: TableBorderEdge = TableBorderEdge{},
    border_strut: EdgeSizes = EdgeSizes{},
    relative_offset_x: f32 = 0.0,
    relative_offset_y: f32 = 0.0,
}

/// Resolved layout geometry for one table caption (`<caption>`).
pub struct DeepTableCaptionLayout {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    side: TableCaptionSide = .Top,
    rect: LayoutRect = LayoutRect{},
    margin: EdgeSizes = EdgeSizes{},
}

/// Resolved layout geometry for one table row (`<tr>`).
pub struct DeepTableRowLayout {
    box_id: u32 = 0,
    dom_node: u32 = 0,
    visual_row: u32 = 0,
    source_row: u32 = 0,
    group_kind: TableRowGroupKind = .RowGroup,
    group_id: u32 = 0,
    rect: LayoutRect = LayoutRect{},
    baseline: f32 = 0.0,
    has_baseline: bool = false,
    relative_offset_x: f32 = 0.0,
    relative_offset_y: f32 = 0.0,
}

/// Resolved layout geometry for one visual table row group (`<thead>`/`<tbody>`/`<tfoot>`).
pub struct DeepTableSectionLayout {
    group_id: u32 = 0,
    kind: TableRowGroupKind = .RowGroup,
    row_start: u32 = 0,
    row_end: u32 = 0,
    rect: LayoutRect = LayoutRect{},
    relative_offset_x: f32 = 0.0,
    relative_offset_y: f32 = 0.0,
}

/// Resolved layout geometry for one `<col>` or `<colgroup>` element.
pub struct DeepTableColumnLayout {
    box_id: u32 = 0,
    col_group_id: u32? = null,
    start_col: u32 = 0,
    span: u32 = 1,
    rect: LayoutRect = LayoutRect{},
}

/// Complete pass-owned output of `layoutDeepTable`.
pub struct DeepTableResult {
    allocator: std.mem.Allocator,
    col_widths: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    col_positions: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    row_heights: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    row_positions: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    row_baselines: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    cells: std.ArrayListUnmanaged(DeepTableCellLayout) = std.ArrayListUnmanaged(DeepTableCellLayout).empty,
    captions: std.ArrayListUnmanaged(DeepTableCaptionLayout) = std.ArrayListUnmanaged(DeepTableCaptionLayout).empty,
    rows: std.ArrayListUnmanaged(DeepTableRowLayout) = std.ArrayListUnmanaged(DeepTableRowLayout).empty,
    sections: std.ArrayListUnmanaged(DeepTableSectionLayout) = std.ArrayListUnmanaged(DeepTableSectionLayout).empty,
    columns: std.ArrayListUnmanaged(DeepTableColumnLayout) = std.ArrayListUnmanaged(DeepTableColumnLayout).empty,
    collapsed_grid: CollapsedBorderGrid,
    outer_border_half_widths: EdgeSizes = EdgeSizes{},
    grid_rect: LayoutRect = LayoutRect{},
    intrinsic_inline: TableIntrinsicInlineSizes = TableIntrinsicInlineSizes{},
    table_width: f32 = 0.0,
    table_height: f32 = 0.0,
    grid_width: f32 = 0.0,
    grid_height: f32 = 0.0,
    top_captions_height: f32 = 0.0,
    bottom_captions_height: f32 = 0.0,
    first_baseline: f32? = null,
    last_baseline: f32? = null,
    num_rows: u32 = 0,
    num_cols: u32 = 0,

    fn deinit(*_) {
        _.col_widths.deinit(_.allocator);
        _.col_positions.deinit(_.allocator);
        _.row_heights.deinit(_.allocator);
        _.row_positions.deinit(_.allocator);
        _.row_baselines.deinit(_.allocator);
        _.cells.deinit(_.allocator);
        _.captions.deinit(_.allocator);
        _.rows.deinit(_.allocator);
        _.sections.deinit(_.allocator);
        _.columns.deinit(_.allocator);
        _.collapsed_grid.deinit();
    }

    /// Finds the cell covering `(visual_row, col)`, including spanning cells.
    fn cellAt(visual_row: u32, col: u32): DeepTableCellLayout? {
        let i: usize = 0;
        while (i < _.cells.items.len) : (i += 1) {
            const c = _.cells.items[i];
            if (visual_row >= c.visual_row && visual_row < c.visual_row + c.rowspan) {
                if (col >= c.col && col < c.col + c.colspan) {
                    return c;
                }
            }
        }
        return null;
    }

    /// Finds a cell layout by its `box_id`.
    fn findCellByBoxId(box_id: u32): DeepTableCellLayout? {
        let i: usize = 0;
        while (i < _.cells.items.len) : (i += 1) {
            if (_.cells.items[i].box_id == box_id) {
                return _.cells.items[i];
            }
        }
        return null;
    }

    /// Returns the total bounding rectangle of the table wrapper (including captions).
    fn tableBoundingBox(): LayoutRect {
        return LayoutRect.new(0.0, 0.0, _.table_width, _.table_height);
    }

    /// Returns the resolved horizontal `[start, end]` span of a column range.
    fn columnRangeSpan(start_col: u32, span: u32): LayoutRect {
        if (span == 0 || _.col_positions.items.len <= start_col) {
            return LayoutRect.zero();
        }
        let end_col = start_col + span;
        if (end_col >= _.col_positions.items.len) {
            end_col = @intCast(_.col_positions.items.len - 1);
        }
        const x0 = _.col_positions.items[start_col];
        const x1 = _.col_positions.items[end_col];
        return LayoutRect.new(tdMinF32(x0, x1), _.grid_rect.y, @abs(x1 - x0), _.grid_rect.height);
    }

    /// Returns the resolved vertical `[start, end]` span of a row range.
    fn rowRangeSpan(start_row: u32, span: u32): LayoutRect {
        if (span == 0 || _.row_positions.items.len <= start_row) {
            return LayoutRect.zero();
        }
        let end_row = start_row + span;
        if (end_row >= _.row_positions.items.len) {
            end_row = @intCast(_.row_positions.items.len - 1);
        }
        const y0 = _.row_positions.items[start_row];
        const y1 = _.row_positions.items[end_row];
        return LayoutRect.new(_.grid_rect.x, tdMinF32(y0, y1), _.grid_rect.width, @abs(y1 - y0));
    }
}

// ============================================================================
// Numeric, Quantization & Edge Helpers
// ============================================================================

fn tdSanitizeNonNegative(val: f32): f32 {
    if (!std.math.isFinite(val) || val < 0.0) {
        return 0.0;
    }
    return val;
}

fn tdMaxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn tdMinF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn tdClampF32(val: f32, lo: f32, hi: f32): f32 {
    if (val < lo) {
        return lo;
    }
    if (val > hi) {
        return hi;
    }
    return val;
}

fn tdClampSpan(span: u32): u32 {
    if (span == 0) {
        return 1;
    }
    if (span > MAX_DEEP_TABLE_SPAN) {
        return MAX_DEEP_TABLE_SPAN;
    }
    return span;
}

/// Normalizes a percentage input into a ratio in `[0.0, +inf)`.
/// Accepts both fractional ratios (e.g. `0.25` for 25%) and 0..100 values
/// when > 1.0 (e.g. `25.0` -> `0.25`), matching CSS percentage conventions.
fn tdNormalizePercentRatio(raw: f32): f32 {
    const clean = tdSanitizeNonNegative(raw);
    if (clean > 1.0) {
        return clean / 100.0;
    }
    return clean;
}

/// Compare sizes at Blink's 26.6 `LayoutUnit` boundary (1/64 CSS px).
/// Comparing the corresponding fixed-point values avoids addition-order noise
/// and magic epsilons when detecting exact maximum guesses.
fn tdSameLayoutUnit(left: f32, right: f32): bool {
    const l_clamped: f64 = @floatCast(tdSanitizeNonNegative(left));
    const r_clamped: f64 = @floatCast(tdSanitizeNonNegative(right));
    const l_scaled = @trunc(l_clamped * LAYOUT_SUBPIXELS_PER_CSS_PIXEL);
    const r_scaled = @trunc(r_clamped * LAYOUT_SUBPIXELS_PER_CSS_PIXEL);
    const l_raw = @as(i64, @intFromFloat(l_scaled));
    const r_raw = @as(i64, @intFromFloat(r_scaled));
    return l_raw == r_raw;
}

/// Floors a CSS pixel quantity down to the nearest 1/64 CSS px LayoutUnit.
fn tdFloorLayoutUnit(val: f32): f32 {
    const clean: f64 = @floatCast(tdSanitizeNonNegative(val));
    const stepped = @floor(clean * LAYOUT_SUBPIXELS_PER_CSS_PIXEL) / LAYOUT_SUBPIXELS_PER_CSS_PIXEL;
    const out: f32 = @floatCast(stepped);
    return out;
}

fn tdFloatFromUsize(n: usize): f32 {
    return @floatFromInt(n);
}

fn tdFloatFromU32(n: u32): f32 {
    return @floatFromInt(n);
}

// ============================================================================
// SUBSYSTEM 1: Row Group Reordering & Complete Slot Grid (table/structure.rs)
// ============================================================================

/// Visual table section (`<thead>`, `<tbody>`, or `<tfoot>`) after CSS 2.1 §17.2
/// section reordering.
pub struct VisualSection {
    group_id: u32 = 0,
    kind: TableRowGroupKind = .RowGroup,
    row_start: usize = 0,
    row_end: usize = 0,
    is_body: bool = true,
    fixed_height: f32? = null,
    percent_height: f32? = null,
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},
    relative: TableRelativeInsets = TableRelativeInsets{},

    fn rowCount(): usize {
        if (_.row_end <= _.row_start) {
            return 0;
        }
        return _.row_end - _.row_start;
    }

    fn isEmpty(): bool {
        return _.row_end <= _.row_start;
    }
}

/// One table row in final visual order, referencing its source row index and
/// contiguous slice of placed cells.
pub struct VisualRow {
    source_row: usize = 0,
    visual_row: usize = 0,
    box_id: u32 = 0,
    dom_node: u32 = 0,
    section_idx: usize = 0,
    group_id: u32 = 0,
    group_kind: TableRowGroupKind = .RowGroup,
    cell_start: usize = 0,
    cell_end: usize = 0,
    fixed_height: f32? = null,
    percent_height: f32? = null,
    visibility_collapse: bool = false,
    relative: TableRelativeInsets = TableRelativeInsets{},
}

/// One placed cell in the resolved slot grid after CSS 2.1 §17.2 row-group
/// reordering and per-row-group rowspan clipping.
pub struct PlacedDeepCell {
    source_row: usize = 0,
    source_cell: usize = 0,
    visual_row: usize = 0,
    col: usize = 0,
    row_span: usize = 1,
    col_span: usize = 1,
    section_idx: usize = 0,
    row_group_idx: u32 = 0,
    box_id: u32 = 0,
    dom_node: u32 = 0,
}

/// One resolved `<col>` or span-only `<colgroup>` track box.
pub struct ResolvedColumnBox {
    source_index: usize = 0,
    box_id: u32 = 0,
    col_group_id: u32? = null,
    is_colgroup: bool = false,
    start_col: usize = 0,
    span: usize = 1,

    fn endCol(): usize {
        return _.start_col + _.span;
    }
}

/// One contiguous `<colgroup>` track range for collapsed-border & layout projection.
pub struct ColumnGroupRange {
    group_id: u32 = 0,
    source_index: usize = 0,
    start_col: usize = 0,
    end_col: usize = 0,

    fn span(): usize {
        if (_.end_col <= _.start_col) {
            return 0;
        }
        return _.end_col - _.start_col;
    }
}

/// Complete visual table structure shared across one numeric layout pass:
/// visual sections, visual rows, placed cells, resolved columns, and column groups.
pub struct DeepTableStructure {
    allocator: std.mem.Allocator,
    sections: std.ArrayListUnmanaged(VisualSection) = std.ArrayListUnmanaged(VisualSection).empty,
    rows: std.ArrayListUnmanaged(VisualRow) = std.ArrayListUnmanaged(VisualRow).empty,
    cells: std.ArrayListUnmanaged(PlacedDeepCell) = std.ArrayListUnmanaged(PlacedDeepCell).empty,
    columns: std.ArrayListUnmanaged(ResolvedColumnBox) = std.ArrayListUnmanaged(ResolvedColumnBox).empty,
    column_groups: std.ArrayListUnmanaged(ColumnGroupRange) = std.ArrayListUnmanaged(ColumnGroupRange).empty,
    column_count: usize = 0,

    static fn initEmpty(allocator: std.mem.Allocator): DeepTableStructure {
        return DeepTableStructure{
            allocator: allocator,
            sections: std.ArrayListUnmanaged(VisualSection).empty,
            rows: std.ArrayListUnmanaged(VisualRow).empty,
            cells: std.ArrayListUnmanaged(PlacedDeepCell).empty,
            columns: std.ArrayListUnmanaged(ResolvedColumnBox).empty,
            column_groups: std.ArrayListUnmanaged(ColumnGroupRange).empty,
            column_count: 0,
        };
    }

    fn deinit(*_) {
        _.sections.deinit(_.allocator);
        _.rows.deinit(_.allocator);
        _.cells.deinit(_.allocator);
        _.columns.deinit(_.allocator);
        _.column_groups.deinit(_.allocator);
    }

    fn rowCount(): usize {
        return _.rows.items.len;
    }

    fn firstRowCellRange(): RowCellRange {
        if (_.rows.items.len == 0) {
            return RowCellRange{ start: 0, end: 0 };
        }
        return RowCellRange{
            start: _.rows.items[0].cell_start,
            end: _.rows.items[0].cell_end,
        };
    }
}

/// Simple half-open index range into `DeepTableStructure.cells`.
pub struct RowCellRange {
    start: usize = 0,
    end: usize = 0,
}

/// Intermediate contiguous source row-group run before CSS 2.1 §17.2 reordering.
struct SourceSectionRun {
    group_id: u32 = 0,
    kind: TableRowGroupKind = .RowGroup,
    row_start: usize = 0,
    row_end: usize = 0,
}

/// Builds the complete visual `DeepTableStructure` from input rows and columns:
/// 1. Collects `<colgroup>`/`<col>` tracks and contiguous column-group ranges.
/// 2. Splits input rows into contiguous row-group runs by `(group_kind, group_id)`.
/// 3. Reorders sections per CSS 2.1 §17.2: first `HeaderGroup` -> all body runs
///    (including any secondary header/footer groups) in document order -> first `FooterGroup`.
/// 4. Places all cells into a conflict-free slot grid within each row group,
///    clipping `rowspan` strictly to the end of its owning row group (`rowspan == 0`
///    spans all remaining rows in the group).
pub fn buildDeepTableStructure(
    allocator: std.mem.Allocator,
    source_rows: []const DeepTableRowSpec,
    source_cols: []const TableColSpec,
): DeepTableStructure! {
    let structure = DeepTableStructure.initEmpty(allocator);
    errdefer structure.deinit();

    // Step 1: Collect explicit `<col>` and `<colgroup>` tracks.
    let col_count: usize = 0;
    let ci: usize = 0;
    while (ci < source_cols.len) : (ci += 1) {
        const spec = source_cols[ci];
        const span: usize = @intCast(spec.effectiveSpan());
        let resolved_group_id = spec.col_group_id;
        if (spec.is_colgroup && resolved_group_id == null) {
            resolved_group_id = spec.box_id;
        }
        structure.columns.append(allocator, ResolvedColumnBox{
            source_index: ci,
            box_id: spec.box_id,
            col_group_id: resolved_group_id,
            is_colgroup: spec.is_colgroup,
            start_col: col_count,
            span: span,
        })?;
        col_count += span;
    }

    // Collect contiguous `<colgroup>` track runs.
    collectColumnGroupRanges(allocator, structure.columns.items, *structure.column_groups)?;

    // Step 2: Partition source rows into contiguous section runs.
    let runs = std.ArrayListUnmanaged(SourceSectionRun).empty;
    defer runs.deinit(allocator);

    let ri: usize = 0;
    while (ri < source_rows.len) {
        const first_row = source_rows[ri];
        let run_end = ri + 1;
        while (run_end < source_rows.len) : (run_end += 1) {
            const candidate = source_rows[run_end];
            if (candidate.group_kind != first_row.group_kind || candidate.group_id != first_row.group_id) {
                break;
            }
        }
        runs.append(allocator, SourceSectionRun{
            group_id: first_row.group_id,
            kind: first_row.group_kind,
            row_start: ri,
            row_end: run_end,
        })?;
        ri = run_end;
    }

    // Step 3: CSS 2.1 §17.2 visual section order:
    // First HeaderGroup -> all bodies (plus extra headers/footers) -> First FooterGroup.
    let first_header_idx: usize? = null;
    let first_footer_idx: usize? = null;
    let body_indices = std.ArrayListUnmanaged(usize).empty;
    defer body_indices.deinit(allocator);

    let rni: usize = 0;
    while (rni < runs.items.len) : (rni += 1) {
        const run = runs.items[rni];
        switch (run.kind) {
            .HeaderGroup => {
                if (first_header_idx == null) {
                    first_header_idx = rni;
                } else {
                    body_indices.append(allocator, rni)?;
                }
            },
            .RowGroup => {
                body_indices.append(allocator, rni)?;
            },
            .FooterGroup => {
                if (first_footer_idx == null) {
                    first_footer_idx = rni;
                } else {
                    body_indices.append(allocator, rni)?;
                }
            },
        }
    }

    let ordered_run_indices = std.ArrayListUnmanaged(usize).empty;
    defer ordered_run_indices.deinit(allocator);

    if (h_idx := first_header_idx) {
        ordered_run_indices.append(allocator, h_idx)?;
    }
    let bi: usize = 0;
    while (bi < body_indices.items.len) : (bi += 1) {
        ordered_run_indices.append(allocator, body_indices.items[bi])?;
    }
    if (f_idx := first_footer_idx) {
        ordered_run_indices.append(allocator, f_idx)?;
    }

    // Materialize visual sections, visual rows, and unplaced cells.
    let oi: usize = 0;
    while (oi < ordered_run_indices.items.len) : (oi += 1) {
        const run_idx = ordered_run_indices.items[oi];
        const run = runs.items[run_idx];
        let is_header_slot = false;
        if (h_idx := first_header_idx) {
            is_header_slot = (run_idx == h_idx);
        }
        let is_footer_slot = false;
        if (f_idx := first_footer_idx) {
            is_footer_slot = (run_idx == f_idx);
        }
        const is_body = !is_header_slot && !is_footer_slot;
        const section_idx = structure.sections.items.len;
        const vis_row_start = structure.rows.items.len;

        const rep_row = source_rows[run.row_start];
        let sr = run.row_start;
        while (sr < run.row_end) : (sr += 1) {
            const row_spec = source_rows[sr];
            const vis_row_idx = structure.rows.items.len;
            const cell_start = structure.cells.items.len;

            let ci_cell: usize = 0;
            while (ci_cell < row_spec.cells.len) : (ci_cell += 1) {
                const cspec = row_spec.cells[ci_cell];
                const cspan: usize = @intCast(cspec.effectiveColspan());
                // Preserve raw rowspan == 0 so placement expands it to end of row group.
                let rspan: usize = @intCast(cspec.rowspan);
                if (rspan > MAX_DEEP_TABLE_SPAN) {
                    rspan = MAX_DEEP_TABLE_SPAN;
                }
                structure.cells.append(allocator, PlacedDeepCell{
                    source_row: sr,
                    source_cell: ci_cell,
                    visual_row: vis_row_idx,
                    col: 0,
                    row_span: rspan,
                    col_span: cspan,
                    section_idx: section_idx,
                    row_group_idx: @intCast(section_idx),
                    box_id: cspec.box_id,
                    dom_node: cspec.dom_node,
                })?;
            }

            structure.rows.append(allocator, VisualRow{
                source_row: sr,
                visual_row: vis_row_idx,
                box_id: row_spec.box_id,
                dom_node: row_spec.dom_node,
                section_idx: section_idx,
                group_id: row_spec.group_id,
                group_kind: row_spec.group_kind,
                cell_start: cell_start,
                cell_end: structure.cells.items.len,
                fixed_height: row_spec.fixed_height,
                percent_height: row_spec.percent_height,
                visibility_collapse: row_spec.visibility_collapse,
                relative: row_spec.relative,
            })?;
        }

        structure.sections.append(allocator, VisualSection{
            group_id: run.group_id,
            kind: run.kind,
            row_start: vis_row_start,
            row_end: structure.rows.items.len,
            is_body: is_body,
            fixed_height: rep_row.group_fixed_height,
            percent_height: rep_row.group_percent_height,
            border_top: rep_row.group_border_top,
            border_right: rep_row.group_border_right,
            border_bottom: rep_row.group_border_bottom,
            border_left: rep_row.group_border_left,
            relative: rep_row.group_relative,
        })?;
    }

    // Step 4: Place cells within each section boundary, strictly clipping rowspan.
    let max_cols = col_count;
    placeCellsWithinRowGroups(
        allocator,
        structure.sections.items,
        structure.rows.items,
        *structure.cells,
        *max_cols,
    )?;

    if (max_cols == 0 && (structure.rows.items.len > 0 || source_cols.len > 0)) {
        structure.column_count = 1;
    } else {
        structure.column_count = max_cols;
    }

    return structure;
}

/// Collects contiguous `<colgroup>` track runs from resolved columns.
fn collectColumnGroupRanges(
    allocator: std.mem.Allocator,
    columns: []const ResolvedColumnBox,
    out: *std.ArrayListUnmanaged(ColumnGroupRange),
)! {
    let i: usize = 0;
    while (i < columns.len) {
        const maybe_gid = columns[i].col_group_id;
        if (gid := maybe_gid) {
            const start_col = columns[i].start_col;
            let end_col = columns[i].endCol();
            const first_source = columns[i].source_index;
            let j = i + 1;
            while (j < columns.len) : (j += 1) {
                if (next_gid := columns[j].col_group_id) {
                    if (next_gid == gid) {
                        end_col = columns[j].endCol();
                        continue;
                    }
                }
                break;
            }
            out.append(allocator, ColumnGroupRange{
                group_id: gid,
                source_index: first_source,
                start_col: start_col,
                end_col: end_col,
            })?;
            i = j;
        } else {
            i += 1;
        }
    }
}

/// Places all cells row-by-row inside each visual section independently.
/// `occupied_until` is cleared at every section boundary so a `rowspan` can
/// NEVER leak across `<thead>`/`<tbody>`/`<tfoot>` boundaries; `rowspan == 0`
/// expands to all remaining rows in the current section, and any oversized
/// `rowspan` is truncated to `remaining_rows`.
fn placeCellsWithinRowGroups(
    allocator: std.mem.Allocator,
    sections: []const VisualSection,
    rows: []const VisualRow,
    cells: *std.ArrayListUnmanaged(PlacedDeepCell),
    max_columns: *usize,
)! {
    let occupied_until = std.ArrayListUnmanaged(usize).empty;
    defer occupied_until.deinit(allocator);

    let si: usize = 0;
    while (si < sections.len) : (si += 1) {
        const sec = sections[si];
        // Fresh occupancy frontier per row-group boundary.
        occupied_until.clearRetainingCapacity();

        const sec_row_count = sec.rowCount();
        let offset: usize = 0;
        while (offset < sec_row_count) : (offset += 1) {
            const row_idx = sec.row_start + offset;
            const remaining_rows = sec_row_count - offset;
            const row = rows[row_idx];
            let cursor: usize = 0;

            let ci = row.cell_start;
            while (ci < row.cell_end) : (ci += 1) {
                let cell = *cells.items[ci];
                const span = if (cell.col_span == 0) @as(usize, 1) else cell.col_span;

                while (true) {
                    const end_col = cursor + span;
                    while (occupied_until.items.len < end_col) {
                        occupied_until.append(allocator, 0)?;
                    }

                    // Check whether all columns `[cursor, end_col)` are free at `row_idx`.
                    let all_free = true;
                    let k = cursor;
                    while (k < end_col) : (k += 1) {
                        if (occupied_until.items[k] > row_idx) {
                            all_free = false;
                            break;
                        }
                    }

                    if (all_free) {
                        cell.col = cursor;
                        if (cell.row_span == 0 || cell.row_span > remaining_rows) {
                            cell.row_span = remaining_rows;
                        }
                        const occupy_end = row_idx + cell.row_span;
                        let fill_k = cursor;
                        while (fill_k < end_col) : (fill_k += 1) {
                            occupied_until.items[fill_k] = occupy_end;
                        }
                        cursor = end_col;
                        if (end_col > max_columns.*) {
                            max_columns.* = end_col;
                        }
                        break;
                    }
                    cursor += 1;
                }
            }
        }
    }
}

// ============================================================================
// SUBSYSTEM 2A: Column Constraint Collection & Fixed Layout (table/columns.rs)
// ============================================================================

/// Builds initial `ColumnTrackConstraint` array from `<colgroup>`/`<col>` specs.
/// Explicit columns start with `has_min = true` (`min_w = 0.0`) so fixed-layout
/// colspan distribution distinguishes explicit columns from implicit ones.
pub fn buildAuthoredColumnConstraints(
    allocator: std.mem.Allocator,
    structure: DeepTableStructure,
    source_cols: []const TableColSpec,
): std.ArrayListUnmanaged(ColumnTrackConstraint)! {
    let constraints = std.ArrayListUnmanaged(ColumnTrackConstraint).empty;
    errdefer constraints.deinit(allocator);

    constraints.ensureTotalCapacity(allocator, structure.column_count)?;
    let i: usize = 0;
    while (i < structure.column_count) : (i += 1) {
        constraints.appendAssumeCapacity(ColumnTrackConstraint.auto());
    }

    let ci: usize = 0;
    while (ci < structure.columns.items.len) : (ci += 1) {
        const col_box = structure.columns.items[ci];
        if (col_box.source_index >= source_cols.len) {
            continue;
        }
        const spec = source_cols[col_box.source_index];
        const end_col = col_box.endCol();
        let track = col_box.start_col;
        while (track < end_col && track < constraints.items.len) : (track += 1) {
            let entry = *constraints.items[track];
            // Record colgroup authored width if present.
            if (spec.group_width_kind == .Px) {
                entry.col_group_width = tdSanitizeNonNegative(spec.group_width_value);
            } else if (spec.group_width_kind == .Percent) {
                entry.col_group_percent = tdNormalizePercentRatio(spec.group_width_value);
            }

            // Apply explicit `<col>` / `<colgroup>` sizing.
            if (px_w := spec.resolvedPxWidth()) {
                entry.min_w = 0.0;
                entry.max_w = px_w;
                entry.has_min = true;
                entry.has_max = true;
                entry.is_fixed = true;
                entry.percent = null;
            } else if (pct_w := spec.resolvedPercentWidth()) {
                entry.min_w = 0.0;
                entry.has_min = true;
                entry.percent = pct_w;
                entry.percent_border_padding = 0.0;
                entry.is_fixed = false;
            } else {
                // Explicit auto column starts with `has_min = true`.
                entry.has_min = true;
            }
        }
    }

    return constraints;
}

/// Converts a `DeepTableCellSpec` into its `CellInlineConstraint`, accounting
/// for `box-sizing`, border/padding insets, authored px/percent widths, and
/// intrinsic min/max content widths.
pub fn buildCellInlineConstraint(
    spec: DeepTableCellSpec,
    collapsed_strut: EdgeSizes,
    border_collapse: bool,
    mode: TableLayoutMode,
): CellInlineConstraint {
    const insets = spec.effectiveInlineInsets(collapsed_strut, border_collapse);
    const raw_min = tdSanitizeNonNegative(spec.min_width);
    const raw_max = tdMaxF32(tdSanitizeNonNegative(spec.max_width), raw_min);

    let min_w = tdMaxF32(raw_min, insets);
    let max_w = tdMaxF32(raw_max, min_w);
    let percent: f32? = null;
    let percent_bp: f32 = 0.0;
    let is_constrained = false;

    switch (spec.width_kind) {
        .Auto => {
            if (mode.isFixed()) {
                min_w = 0.0;
                max_w = 0.0;
            }
        },
        .Px => {
            const authored_raw = tdSanitizeNonNegative(spec.width_value);
            const authored_outer = if (spec.is_border_box) tdMaxF32(authored_raw, insets) else (authored_raw + insets);
            is_constrained = true;
            if (mode.isFixed()) {
                min_w = authored_outer;
                max_w = authored_outer;
            } else {
                max_w = tdMaxF32(authored_outer, min_w);
            }
        },
        .Percent => {
            const ratio = tdNormalizePercentRatio(spec.width_value);
            percent = ratio;
            percent_bp = if (spec.is_border_box) 0.0 else insets;
            if (mode.isFixed()) {
                min_w = percent_bp;
                max_w = percent_bp;
            } else {
                max_w = tdMaxF32(max_w, percent_bp);
            }
        },
    }

    return CellInlineConstraint{
        min_w: min_w,
        max_w: max_w,
        percent: percent,
        percent_border_padding: percent_bp,
        is_constrained: is_constrained,
    };
}

/// Optional wrapper for aggregating single-column cells per column.
struct OptionalCellConstraint {
    has_value: bool = false,
    value: CellInlineConstraint = CellInlineConstraint{},
}

/// Collects single-column cell constraints and `colspan > 1` span constraints
/// from the table structure (first visual row only in `Fixed` mode, all rows
/// in `Automatic` mode), then merges them into `column_constraints`.
pub fn applyCellConstraints(
    allocator: std.mem.Allocator,
    column_constraints: *std.ArrayListUnmanaged(ColumnTrackConstraint),
    single_cells: []const CellInlineConstraint,
    single_present: []const bool,
    cell_spans: *[]CellSpanConstraint,
    inline_border_spacing: f32,
    mode: TableLayoutMode,
)! {
    while (column_constraints.items.len < single_cells.len) {
        column_constraints.append(allocator, ColumnTrackConstraint.auto())?;
    }

    let i: usize = 0;
    while (i < single_cells.len && i < single_present.len) : (i += 1) {
        if (single_present[i]) {
            let col = *column_constraints.items[i];
            col.encompassCell(single_cells[i], mode);
        }
    }

    if (mode.isFixed()) {
        distributeFixedCellSpans(column_constraints.items, cell_spans, inline_border_spacing);
    } else {
        distributeAutoCellSpans(allocator, column_constraints.items, cell_spans, inline_border_spacing)?;
    }

    // Percentage normalization and min <= max invariant enforcement.
    // Automatic mode clips cumulative percentages to remaining fraction `1.0 - total`
    // (Blink/CSS Tables 3); if total > 1.0 in Fixed mode, scales proportionally.
    let total_percent: f32 = 0.0;
    let c: usize = 0;
    while (c < column_constraints.items.len) : (c += 1) {
        let col = *column_constraints.items[c];
        if (p := col.percent) {
            if (!mode.isFixed()) {
                const rem = tdMaxF32(1.0 - total_percent, 0.0);
                const clipped = tdMinF32(p, rem);
                col.percent = clipped;
                total_percent += clipped;
            } else {
                total_percent += p;
            }
        }
        const floor = col.minOrZero();
        if (!col.has_max) {
            col.max_w = floor;
            col.has_max = true;
        } else {
            col.max_w = tdMaxF32(col.max_w, floor);
        }
    }

    if (total_percent > 1.0) {
        let k: usize = 0;
        while (k < column_constraints.items.len) : (k += 1) {
            let col = *column_constraints.items[k];
            if (p := col.percent) {
                col.percent = p / total_percent;
            }
        }
    }
}

/// Normalizes percentage column constraints proportionally whenever their sum
/// exceeds `1.0` (100%), preserving relative ratios across all percentage tracks.
pub fn normalizeColumnPercentages(constraints: *[]ColumnTrackConstraint) {
    let total_percent: f32 = 0.0;
    let i: usize = 0;
    while (i < constraints.*.len) : (i += 1) {
        if (p := constraints.*[i].percent) {
            total_percent += tdSanitizeNonNegative(p);
        }
    }
    if (total_percent <= 1.0) {
        return;
    }
    let j: usize = 0;
    while (j < constraints.*.len) : (j += 1) {
        if (p := constraints.*[j].percent) {
            constraints.*[j].percent = tdSanitizeNonNegative(p) / total_percent;
        }
    }
}

/// Minimum column extent used by fixed table layout before the authored table
/// inline size is applied (fixed-layout subset of Blink's `ComputeGridInlineMinMax`).
pub fn fixedGridMinInlineSize(constraints: []const ColumnTrackConstraint): f32 {
    let sum: f32 = 0.0;
    let i: usize = 0;
    while (i < constraints.len) : (i += 1) {
        sum += constraints[i].fixedGridMinInlineSize();
    }
    return sum;
}

/// Insertion sort for `CellSpanConstraint` by `(span ASC, start_col ASC)`.
fn tdSortCellSpans(spans: *[]CellSpanConstraint) {
    let i: usize = 1;
    while (i < spans.len) : (i += 1) {
        const key = spans[i];
        let j = i;
        while (j > 0) {
            const prev = spans[j - 1];
            const prev_greater = (prev.span > key.span) || (prev.span == key.span && prev.start_col > key.start_col);
            if (!prev_greater) {
                break;
            }
            spans[j] = prev;
            j -= 1;
        }
        spans[j] = key;
    }
}

/// Project first-row wide-cell constraints onto fixed-layout columns.
/// Mirrors Blink's `DistributeColspanCellToColumnsFixed`: shorter spans are
/// applied first, inner border spacing is excluded from the cell measure,
/// existing column measures retain priority, and percentage constraints are
/// copied only to unconstrained columns.
pub fn distributeFixedCellSpans(
    column_constraints: *[]ColumnTrackConstraint,
    cell_spans: *[]CellSpanConstraint,
    inline_border_spacing: f32,
) {
    tdSortCellSpans(cell_spans);

    const spacing = tdSanitizeNonNegative(inline_border_spacing);
    let si: usize = 0;
    while (si < cell_spans.len) : (si += 1) {
        const sc = cell_spans[si];
        if (sc.start_col >= column_constraints.len) {
            continue;
        }
        const avail = column_constraints.len - sc.start_col;
        const effective_span = if (sc.span < avail) sc.span else avail;
        if (effective_span == 0) {
            continue;
        }

        const inner_spacing = spacing * tdFloatFromUsize(effective_span - 1);
        const min_inline = if (sc.cell.is_constrained) tdMaxF32(sc.cell.min_w - inner_spacing, 0.0) else 0.0;
        const max_inline = tdMaxF32(sc.cell.max_w - inner_spacing, 0.0);
        const span_f = tdFloatFromUsize(effective_span);
        const min_share = min_inline / span_f;
        const max_share = max_inline / span_f;

        let pct_share: f32? = null;
        if (cp := sc.cell.percent) {
            pct_share = cp / span_f;
        }

        let offset: usize = 0;
        while (offset < effective_span) : (offset += 1) {
            let col = *column_constraints[sc.start_col + offset];
            const is_last = (offset + 1 == effective_span);
            const dist_min = if (is_last) (min_inline - min_share * tdFloatFromUsize(offset)) else min_share;
            const dist_max = if (is_last) (max_inline - max_share * tdFloatFromUsize(offset)) else max_share;

            if (!col.has_min) {
                col.min_w = tdMaxF32(dist_min, 0.0);
                col.has_min = true;
                if (sc.cell.is_constrained) {
                    col.is_fixed = true;
                }
            }
            if (!col.has_max) {
                col.max_w = tdMaxF32(dist_max, col.minOrZero());
                col.has_max = true;
                if (sc.cell.is_constrained) {
                    col.is_fixed = true;
                }
            }
            if (col.percent == null && !col.is_fixed) {
                col.percent = pct_share;
                // Wide percentage cell border/padding belongs to the spanning cell,
                // not to any individual spanned column.
                col.percent_border_padding = 0.0;
            }
        }
    }
}

/// Synchronize fixed-table column constraints with the assignable inline size.
/// Mirrors Blink's `SynchronizeAssignableTableInlineSizeAndColumnsFixed`:
/// non-zero fixed columns are assigned first, percentages second, and auto
/// columns receive the remainder. Fixed/percentage columns grow only when no
/// auto column exists, and over-constrained groups shrink proportionally.
/// Explicit zero-width columns stay zero unless every column is zero-width.
pub fn distributeFixedColumns(
    allocator: std.mem.Allocator,
    assignable_inline_size: f32,
    constraints: []const ColumnTrackConstraint,
): std.ArrayListUnmanaged(f32)! {
    let sizes = std.ArrayListUnmanaged(f32).empty;
    errdefer sizes.deinit(allocator);

    if (constraints.len == 0) {
        return sizes;
    }

    sizes.ensureTotalCapacity(allocator, constraints.len)?;
    let init_i: usize = 0;
    while (init_i < constraints.len) : (init_i += 1) {
        sizes.appendAssumeCapacity(0.0);
    }

    const target = tdSanitizeNonNegative(assignable_inline_size);
    let percent_count: usize = 0;
    let auto_count: usize = 0;
    let fixed_count: usize = 0;
    let zero_fixed_count: usize = 0;
    let total_percent: f32 = 0.0;
    let total_fixed: f32 = 0.0;

    let i: usize = 0;
    while (i < constraints.len) : (i += 1) {
        const c = constraints[i];
        if (pct_sz := c.resolvedPercent(target)) {
            percent_count += 1;
            total_percent += pct_sz;
        } else if (fix_sz := c.fixedInlineSize()) {
            if (fix_sz > 0.0) {
                fixed_count += 1;
                total_fixed += fix_sz;
            } else {
                zero_fixed_count += 1;
            }
        } else {
            auto_count += 1;
        }
    }

    let assigned: f32 = 0.0;
    let last_assigned: usize? = null;

    // Pass 1: Non-zero fixed columns.
    if (fixed_count > 0) {
        const target_fixed = tdMaxF32(target - total_percent, 0.0);
        const should_grow = total_fixed < target_fixed && auto_count == 0;
        const should_shrink = total_fixed > target;
        const scale: f32 = if (should_grow || should_shrink) (target_fixed / total_fixed) else 1.0;

        let idx: usize = 0;
        while (idx < constraints.len) : (idx += 1) {
            if (val := constraints[idx].fixedInlineSize()) {
                if (val > 0.0) {
                    const sz = val * scale;
                    sizes.items[idx] = sz;
                    assigned += sz;
                    last_assigned = idx;
                }
            }
        }
    }

    if (assigned >= target) {
        tdAbsorbFixedRoundingRemainder(sizes.items, last_assigned, target, assigned);
        return sizes;
    }

    // Pass 2: Percentage columns.
    if (percent_count > 0) {
        const available = target - assigned;
        const should_grow = total_percent < available && auto_count == 0;
        const should_shrink = total_percent > available;
        let scale: f32 = 1.0;
        if (should_grow || should_shrink) {
            scale = if (total_percent > 0.0) (available / total_percent) else 0.0;
        }
        const equal_share = available / tdFloatFromUsize(percent_count);

        let idx: usize = 0;
        while (idx < constraints.len) : (idx += 1) {
            if (pct_sz := constraints[idx].resolvedPercent(target)) {
                const sz = if (total_percent > 0.0) (pct_sz * scale) else equal_share;
                sizes.items[idx] = sz;
                assigned += sz;
                last_assigned = idx;
            }
        }
    }

    // Pass 3: Auto columns (or zero-fixed columns when every column is zero-fixed).
    const distribute_zero_fixed = (zero_fixed_count == constraints.len);
    const recipient_count = if (distribute_zero_fixed) zero_fixed_count else auto_count;
    if (recipient_count > 0) {
        const share = tdMaxF32(target - assigned, 0.0) / tdFloatFromUsize(recipient_count);
        let idx: usize = 0;
        while (idx < constraints.len) : (idx += 1) {
            const c = constraints[idx];
            const receives = c.receivesAutoDistribution() || (distribute_zero_fixed && c.isZeroInlineSizeConstrained());
            if (!receives) {
                continue;
            }
            sizes.items[idx] = share;
            assigned += share;
            last_assigned = idx;
        }
    }

    tdAbsorbFixedRoundingRemainder(sizes.items, last_assigned, target, assigned);
    return sizes;
}

fn tdAbsorbFixedRoundingRemainder(sizes: *[]f32, last_assigned: usize?, target: f32, assigned: f32) {
    if (idx := last_assigned) {
        if (idx < sizes.len) {
            sizes[idx] = tdMaxF32(sizes[idx] + target - assigned, 0.0);
        }
    }
}

// ============================================================================
// SUBSYSTEM 2B: CSS Tables 3 Automatic Column Sizing (table/columns/auto.rs)
// ============================================================================

/// The four guesses from CSS Tables 3's width-distribution algorithm.
/// Named fields make phase boundaries explicit and prevent an array index
/// from silently coupling two different guesses.
pub struct AutomaticColumnGuesses {
    minimum: f32 = 0.0,
    percentage: f32 = 0.0,
    specified: f32 = 0.0,
    maximum: f32 = 0.0,

    static fn collect(target_inline_size: f32, constraints: []const ColumnTrackConstraint): AutomaticColumnGuesses {
        let minimum: f32 = 0.0;
        let percentage: f32 = 0.0;
        let specified: f32 = 0.0;
        let maximum: f32 = 0.0;

        let i: usize = 0;
        while (i < constraints.len) : (i += 1) {
            const col = constraints[i];
            const min_v = col.minOrZero();
            const max_v = col.maxOrMin();
            minimum += min_v;

            switch (col.classify()) {
                .Percentage => {
                    const pct_v = tdResolvedPercentageSize(col, target_inline_size);
                    percentage += pct_v;
                    specified += pct_v;
                    maximum += pct_v;
                },
                .Constrained => {
                    percentage += min_v;
                    specified += max_v;
                    maximum += max_v;
                },
                .Automatic => {
                    percentage += min_v;
                    specified += min_v;
                    maximum += max_v;
                },
            }
        }

        return AutomaticColumnGuesses{
            minimum: minimum,
            percentage: percentage,
            specified: specified,
            maximum: maximum,
        };
    }

    fn phaseFor(target_inline_size: f32): DistributionPhase {
        if (target_inline_size <= _.minimum) {
            return .Minimum;
        }
        if (target_inline_size <= _.percentage) {
            return .Percentage;
        }
        if (target_inline_size <= _.specified) {
            return .Specified;
        }
        if (target_inline_size <= _.maximum || tdSameLayoutUnit(target_inline_size, _.maximum)) {
            return .Maximum;
        }
        return .AboveMaximum;
    }
}

/// Growth rule descriptor for distributing excess width in one phase.
struct GrowthRule {
    kind: GrowthRuleKind = .AutomaticTowardMaximum,
    target_inline_size: f32 = 0.0,

    fn receives(col: ColumnTrackConstraint): bool {
        const cls = col.classify();
        switch (_.kind) {
            .PercentageTowardResolved, .PercentageAboveMaximum => return cls == .Percentage,
            .ConstrainedTowardMaximum, .ConstrainedAboveMaximum => return cls == .Constrained,
            .AutomaticTowardMaximum, .AutomaticAboveMaximum => return cls == .Automatic,
        }
    }

    fn weight(col: ColumnTrackConstraint): f32 {
        switch (_.kind) {
            .PercentageTowardResolved => {
                return tdMaxF32(tdResolvedPercentageSize(col, _.target_inline_size) - col.minOrZero(), 0.0);
            },
            .ConstrainedTowardMaximum, .AutomaticTowardMaximum => {
                return tdMaxF32(col.maxOrMin() - col.minOrZero(), 0.0);
            },
            .AutomaticAboveMaximum, .ConstrainedAboveMaximum => {
                return tdMaxF32(col.maxOrMin(), 0.0);
            },
            .PercentageAboveMaximum => {
                if (p := col.percent) {
                    return tdSanitizeNonNegative(p);
                }
                return 0.0;
            },
        }
    }
}

fn tdResolvedPercentageSize(col: ColumnTrackConstraint, target_inline_size: f32): f32 {
    if (resolved := col.resolvedPercent(target_inline_size)) {
        return resolved;
    }
    return col.minOrZero();
}

/// Compute CSS Tables `GRID_MIN` / `GRID_MAX`, including undistributable space
/// (border-spacing, table borders, and table padding) that cannot be assigned
/// to any individual column.
pub fn computeGridInlineMinMax(
    constraints: []const ColumnTrackConstraint,
    undistributable_space: f32,
    layout_mode: TableLayoutMode,
): TableGridInlineMinMax {
    let min_sum: f32 = 0.0;
    let max_sum: f32 = 0.0;
    let percent_max_estimate: f32 = 0.0;
    let non_percent_max_sum: f32 = 0.0;
    let percent_sum: f32 = 0.0;

    let i: usize = 0;
    while (i < constraints.len) : (i += 1) {
        const col = constraints[i];
        const col_min = col.minOrZero();
        const col_max = col.maxOrMin();

        if (layout_mode.isFixed() && col.fixedInlineSize() != null) {
            min_sum += col_max;
        } else {
            min_sum += col_min;
        }
        max_sum += col_max;

        if (pct := col.percent) {
            percent_sum += pct;
            if (pct > 0.0 && col_max > 0.0) {
                const net_max = tdMaxF32(col_max - tdSanitizeNonNegative(col.percent_border_padding), 0.0);
                percent_max_estimate = tdMaxF32(percent_max_estimate, net_max / pct);
            }
        } else {
            non_percent_max_sum += col_max;
        }
    }

    percent_sum = tdClampF32(percent_sum, 0.0, 1.0);
    if (percent_sum > 0.0) {
        if (non_percent_max_sum > 0.0) {
            const size_from_pct_and_fixed: f32 = if (percent_sum >= 1.0)
                TABLE_MAX_INLINE_SIZE
            else
                (non_percent_max_sum / (1.0 - percent_sum));
            max_sum = tdMaxF32(max_sum, size_from_pct_and_fixed);
        }
        max_sum = tdMaxF32(max_sum, percent_max_estimate);
    }

    const extra = tdSanitizeNonNegative(undistributable_space);
    const grid_min = min_sum + extra;
    const grid_max = tdMaxF32(max_sum, min_sum) + extra;
    return TableGridInlineMinMax{
        min_w: grid_min,
        max_w: grid_max,
    };
}

/// Distribute an automatic table's assignable inline size using the CSS Tables 3
/// minimum, percentage, specified, and maximum guesses.
pub fn distributeAutoColumns(
    allocator: std.mem.Allocator,
    target_inline_size: f32,
    constraints: []const ColumnTrackConstraint,
    sizing_target: AutomaticTableSizingTarget,
): std.ArrayListUnmanaged(f32)! {
    let sizes = std.ArrayListUnmanaged(f32).empty;
    errdefer sizes.deinit(allocator);

    if (constraints.len == 0) {
        return sizes;
    }

    const guesses = AutomaticColumnGuesses.collect(target_inline_size, constraints);
    const target = tdMaxF32(tdMaxF32(target_inline_size, guesses.minimum), 0.0);
    const phase = guesses.phaseFor(target);

    sizes.ensureTotalCapacity(allocator, constraints.len)?;
    let init_i: usize = 0;
    while (init_i < constraints.len) : (init_i += 1) {
        sizes.appendAssumeCapacity(constraints[init_i].minOrZero());
    }

    let fills_target = true;
    switch (phase) {
        .Minimum => {
            fills_target = true;
        },
        .Percentage => {
            tdDistributeGrowth(
                sizes.items,
                constraints,
                target - guesses.minimum,
                GrowthRule{
                    kind: .PercentageTowardResolved,
                    target_inline_size: target,
                },
            );
            fills_target = true;
        },
        .Specified => {
            tdSetPercentageColumns(sizes.items, constraints, target);
            tdDistributeGrowth(
                sizes.items,
                constraints,
                target - guesses.percentage,
                GrowthRule{
                    kind: .ConstrainedTowardMaximum,
                    target_inline_size: target,
                },
            );
            fills_target = true;
        },
        .Maximum => {
            const exact_match = tdSameLayoutUnit(target, guesses.maximum);
            let i: usize = 0;
            while (i < constraints.len) : (i += 1) {
                const col = constraints[i];
                switch (col.classify()) {
                    .Percentage => {
                        sizes.items[i] = tdResolvedPercentageSize(col, target);
                    },
                    .Constrained => {
                        sizes.items[i] = col.maxOrMin();
                    },
                    .Automatic => {
                        sizes.items[i] = if (exact_match) col.maxOrMin() else col.minOrZero();
                    },
                }
            }
            if (!exact_match) {
                tdDistributeGrowth(
                    sizes.items,
                    constraints,
                    target - guesses.specified,
                    GrowthRule{
                        kind: .AutomaticTowardMaximum,
                        target_inline_size: target,
                    },
                );
            }
            fills_target = true;
        },
        .AboveMaximum => {
            let i: usize = 0;
            while (i < constraints.len) : (i += 1) {
                const col = constraints[i];
                switch (col.classify()) {
                    .Percentage => {
                        sizes.items[i] = tdResolvedPercentageSize(col, target);
                    },
                    .Constrained, .Automatic => {
                        sizes.items[i] = col.maxOrMin();
                    },
                }
            }
            if (rule := tdAboveMaximumGrowthRule(constraints, sizing_target, target)) {
                tdDistributeGrowth(sizes.items, constraints, target - guesses.maximum, rule);
                fills_target = true;
            } else {
                // An intrinsic colspan maximum does not enlarge columns that
                // are all explicitly constrained.
                fills_target = false;
            }
        },
    }

    if (fills_target) {
        tdAbsorbAutoRemainder(sizes.items, target);
    }
    return sizes;
}

fn tdDistributeGrowth(
    sizes: *[]f32,
    constraints: []const ColumnTrackConstraint,
    distributable: f32,
    rule: GrowthRule,
) {
    if (distributable <= 0.0) {
        return;
    }
    let recipient_count: usize = 0;
    let total_weight: f32 = 0.0;
    let i: usize = 0;
    while (i < constraints.len) : (i += 1) {
        if (rule.receives(constraints[i])) {
            recipient_count += 1;
            total_weight += rule.weight(constraints[i]);
        }
    }
    if (recipient_count == 0) {
        return;
    }

    let remaining = distributable;
    let last_idx: usize? = null;
    let j: usize = 0;
    while (j < constraints.len) : (j += 1) {
        if (!rule.receives(constraints[j])) {
            continue;
        }
        last_idx = j;
        const delta: f32 = if (total_weight > 0.0)
            (distributable * rule.weight(constraints[j]) / total_weight)
        else
            (distributable / tdFloatFromUsize(recipient_count));
        sizes[j] += delta;
        remaining -= delta;
    }
    if (idx := last_idx) {
        sizes[idx] = tdMaxF32(sizes[idx] + remaining, 0.0);
    }
}

fn tdSetPercentageColumns(
    sizes: *[]f32,
    constraints: []const ColumnTrackConstraint,
    target_inline_size: f32,
) {
    let i: usize = 0;
    while (i < constraints.len && i < sizes.len) : (i += 1) {
        if (constraints[i].classify() == .Percentage) {
            sizes[i] = tdResolvedPercentageSize(constraints[i], target_inline_size);
        }
    }
}

fn tdHasColumnClass(constraints: []const ColumnTrackConstraint, cls: AutomaticColumnClass): bool {
    let i: usize = 0;
    while (i < constraints.len) : (i += 1) {
        if (constraints[i].classify() == cls) {
            return true;
        }
    }
    return false;
}

fn tdAboveMaximumGrowthRule(
    constraints: []const ColumnTrackConstraint,
    sizing_target: AutomaticTableSizingTarget,
    target_inline_size: f32,
): GrowthRule? {
    // CSS Tables 3 priority order above maximum:
    // 1. Non-percentage, non-fixed (Automatic) columns
    // 2. Fixed (Constrained) columns (only when sizing_target allows)
    // 3. Percentage columns
    if (tdHasColumnClass(constraints, .Automatic)) {
        return GrowthRule{
            kind: .AutomaticAboveMaximum,
            target_inline_size: target_inline_size,
        };
    }
    if (sizing_target.growsConstrainedColumns() && tdHasColumnClass(constraints, .Constrained)) {
        return GrowthRule{
            kind: .ConstrainedAboveMaximum,
            target_inline_size: target_inline_size,
        };
    }
    if (tdHasColumnClass(constraints, .Percentage)) {
        return GrowthRule{
            kind: .PercentageAboveMaximum,
            target_inline_size: target_inline_size,
        };
    }
    return null;
}

fn tdAbsorbAutoRemainder(sizes: *[]f32, target: f32) {
    if (sizes.len == 0) {
        return;
    }
    let assigned: f32 = 0.0;
    let i: usize = 0;
    while (i < sizes.len) : (i += 1) {
        assigned += sizes[i];
    }
    const last = sizes.len - 1;
    sizes[last] = tdMaxF32(sizes[last] + target - assigned, 0.0);
}

/// CSS Tables 3 four-tier priority bucket distributor for excess `colspan > 1`
/// width over a contiguous slice of column constraints:
/// - Tier 1: non-percentage, non-fixed (`Automatic`) columns
/// - Tier 2: fixed (`Constrained`) columns
/// - Tier 3: percentage (`Percentage`) columns
/// - Tier 4: all covered columns in the span (equal fallback)
/// Returns `true` if excess was distributed into at least one column.
pub fn distributeColspanExcessByFourTiers(
    column_span: *[]ColumnTrackConstraint,
    excess: f32,
    apply_to_min: bool,
    allow_constrained_growth: bool,
): bool {
    if (excess <= 0.0 || column_span.len == 0) {
        return false;
    }

    // Determine highest-priority non-empty tier among the 4 CSS Tables 3 buckets.
    let tier: u8 = 4;
    let has_auto = false;
    let has_fixed = false;
    let has_percent = false;

    let i: usize = 0;
    while (i < column_span.len) : (i += 1) {
        switch (column_span[i].classify()) {
            .Automatic => has_auto = true,
            .Constrained => has_fixed = true,
            .Percentage => has_percent = true,
        }
    }

    if (has_auto) {
        tier = 1;
    } else if (has_fixed && (apply_to_min || allow_constrained_growth)) {
        tier = 2;
    } else if (has_percent) {
        tier = 3;
    } else {
        tier = 4;
    }

    let eligible_count: usize = 0;
    let total_weight: f32 = 0.0;
    let k: usize = 0;
    while (k < column_span.len) : (k += 1) {
        const col = column_span[k];
        if (!tdColumnInTier(col, tier)) {
            continue;
        }
        eligible_count += 1;
        total_weight += tdTierWeight(col, tier, apply_to_min);
    }

    if (eligible_count == 0) {
        return false;
    }

    let remaining = excess;
    let last_idx: usize? = null;
    let m: usize = 0;
    while (m < column_span.len) : (m += 1) {
        let col = *column_span[m];
        if (!tdColumnInTier(col.*, tier)) {
            continue;
        }
        last_idx = m;
        const w = tdTierWeight(col.*, tier, apply_to_min);
        const delta: f32 = if (total_weight > 0.0)
            (excess * w / total_weight)
        else
            (excess / tdFloatFromUsize(eligible_count));
        if (apply_to_min) {
            col.min_w = col.minOrZero() + delta;
            col.has_min = true;
            col.max_w = tdMaxF32(col.maxOrMin(), col.min_w);
            col.has_max = true;
        } else {
            col.max_w = col.maxOrMin() + delta;
            col.has_max = true;
        }
        remaining -= delta;
    }

    if (idx := last_idx) {
        let last_col = *column_span[idx];
        if (apply_to_min) {
            last_col.min_w = tdMaxF32(last_col.min_w + remaining, 0.0);
            last_col.max_w = tdMaxF32(last_col.maxOrMin(), last_col.min_w);
        } else {
            last_col.max_w = tdMaxF32(last_col.max_w + remaining, last_col.minOrZero());
        }
    }
    return true;
}

fn tdColumnInTier(col: ColumnTrackConstraint, tier: u8): bool {
    const cls = col.classify();
    if (tier == 1) {
        return cls == .Automatic;
    }
    if (tier == 2) {
        return cls == .Constrained;
    }
    if (tier == 3) {
        return cls == .Percentage;
    }
    return true;
}

fn tdTierWeight(col: ColumnTrackConstraint, tier: u8, apply_to_min: bool): f32 {
    if (tier == 3) {
        if (p := col.percent) {
            return tdSanitizeNonNegative(p);
        }
        return 0.0;
    }
    if (apply_to_min) {
        const span_gap = tdMaxF32(col.maxOrMin() - col.minOrZero(), 0.0);
        if (span_gap > 0.0) {
            return span_gap;
        }
        return col.maxOrMin();
    }
    return col.maxOrMin();
}

/// Project wide automatic-layout cells (`colspan > 1`) onto the columns they
/// span in shortest-span order. Handles percentage surplus distribution onto
/// non-percentage spanned columns, then distributes `cell_min` and `cell_max`
/// using the CSS Tables 3 four-guess allocator (with 4-tier priority fallback
/// whenever residual min/max deficit remains).
pub fn distributeAutoCellSpans(
    allocator: std.mem.Allocator,
    columns: *[]ColumnTrackConstraint,
    cell_spans: *[]CellSpanConstraint,
    inline_border_spacing: f32,
)! {
    tdSortCellSpans(cell_spans);

    const spacing = tdSanitizeNonNegative(inline_border_spacing);
    let si: usize = 0;
    while (si < cell_spans.len) : (si += 1) {
        const sc = cell_spans[si];
        if (sc.start_col >= columns.len) {
            continue;
        }
        const avail = columns.len - sc.start_col;
        const effective_span = if (sc.span < avail) sc.span else avail;
        if (effective_span == 0) {
            continue;
        }
        let col_span = columns[sc.start_col..(sc.start_col + effective_span)];
        const inner_spacing = spacing * tdFloatFromUsize(effective_span - 1);
        const cell_min = tdMaxF32(sc.cell.min_w - inner_spacing, 0.0);
        const cell_max = tdMaxF32(sc.cell.max_w - inner_spacing, 0.0);

        // Step 1: Distribute spanning percentage surplus onto non-percentage columns.
        if (cell_pct := sc.cell.percent) {
            let cols_pct: f32 = 0.0;
            let non_pct_count: usize = 0;
            let non_pct_max_sum: f32 = 0.0;
            let ci: usize = 0;
            while (ci < col_span.len) : (ci += 1) {
                if (cp := col_span[ci].percent) {
                    cols_pct += cp;
                } else {
                    non_pct_count += 1;
                    non_pct_max_sum += col_span[ci].maxOrMin();
                }
            }
            const surplus = cell_pct - cols_pct;
            if (surplus > 0.0 && non_pct_count > 0) {
                let ci2: usize = 0;
                while (ci2 < col_span.len) : (ci2 += 1) {
                    let col = *col_span[ci2];
                    if (col.percent == null) {
                        const share: f32 = if (non_pct_max_sum > 0.0)
                            (surplus * col.maxOrMin() / non_pct_max_sum)
                        else
                            (surplus / tdFloatFromUsize(non_pct_count));
                        col.percent = share;
                    }
                }
            }
        }

        // Step 2: Distribute cell minimum width across spanned columns.
        let min_sizes = distributeAutoColumns(allocator, cell_min, col_span, .Constrained)?;
        defer min_sizes.deinit(allocator);

        let sum_min_after: f32 = 0.0;
        let mi: usize = 0;
        while (mi < col_span.len && mi < min_sizes.items.len) : (mi += 1) {
            let col = *col_span[mi];
            const raised = tdMaxF32(col.minOrZero(), min_sizes.items[mi]);
            col.min_w = raised;
            col.has_min = true;
            sum_min_after += raised;
        }
        if (cell_min > sum_min_after) {
            * = distributeColspanExcessByFourTiers(col_span, cell_min - sum_min_after, true, true);
        }

        // Step 3: Distribute cell maximum width across spanned columns.
        const max_target: AutomaticTableSizingTarget = if (sc.cell.is_constrained) .Constrained else .Intrinsic;
        let max_sizes = distributeAutoColumns(allocator, cell_max, col_span, max_target)?;
        defer max_sizes.deinit(allocator);

        let sum_max_after: f32 = 0.0;
        let xi: usize = 0;
        while (xi < col_span.len && xi < max_sizes.items.len) : (xi += 1) {
            let col = *col_span[xi];
            const raised = tdMaxF32(tdMaxF32(col.maxOrMin(), col.minOrZero()), max_sizes.items[xi]);
            col.max_w = raised;
            col.has_max = true;
            sum_max_after += raised;
        }
        if (cell_max > sum_max_after && sc.cell.is_constrained) {
            * = distributeColspanExcessByFourTiers(col_span, cell_max - sum_max_after, false, true);
        }
    }
}

/// Computes the table's final border-box inline size by coupling `GRID_MIN`,
/// `GRID_MAX`, caption minimum width (`table_w >= max(grid_min_w, caption_min_w)`),
/// authored `width`/`min-width`/`max-width`, and `available_width`.
pub fn resolveTableUsedInlineSize(
    grid: TableGridInlineMinMax,
    caption_min_w: f32,
    cfg: DeepTableConfig,
    outer_border_inline: f32,
): f32 {
    const cap_min = tdSanitizeNonNegative(caption_min_w);
    const floor_w = tdMaxF32(grid.min_w, cap_min);
    const avail_w = tdSanitizeNonNegative(cfg.available_width);
    const pad_inline = cfg.tablePaddingInline();
    const border_pad = outer_border_inline + pad_inline;

    let preferred: f32? = null;
    if (ew := cfg.explicit_width) {
        const raw = tdSanitizeNonNegative(ew);
        if (cfg.is_border_box) {
            preferred = raw;
        } else {
            preferred = raw + border_pad;
        }
    }

    let min_limit: f32 = 0.0;
    if (mw := cfg.min_width) {
        const raw_min = tdSanitizeNonNegative(mw);
        min_limit = if (cfg.is_border_box) raw_min else (raw_min + border_pad);
    }

    let max_limit: f32? = null;
    if (xw := cfg.max_width) {
        const raw_max = tdSanitizeNonNegative(xw);
        max_limit = if (cfg.is_border_box) raw_max else (raw_max + border_pad);
    }

    let used: f32 = 0.0;
    if (pref := preferred) {
        used = pref;
        if (mx := max_limit) {
            used = tdMinF32(used, mx);
        }
        used = tdMaxF32(used, min_limit);
        used = tdMaxF32(used, floor_w);
    } else if (cfg.fixed_layout) {
        // Fixed layout without explicit width falls back to shrink-to-fit / available.
        used = tdMinF32(tdMaxF32(grid.max_w, floor_w), tdMaxF32(avail_w, floor_w));
        if (mx := max_limit) {
            used = tdMinF32(used, mx);
        }
        used = tdMaxF32(used, min_limit);
        used = tdMaxF32(used, floor_w);
    } else {
        // CSS Tables 3 automatic shrink-to-fit:
        // `clamp(max(grid_min, caption_min), available_width, grid_max)`
        const shrink_to_fit = tdMinF32(tdMaxF32(floor_w, avail_w), tdMaxF32(grid.max_w, floor_w));
        used = shrink_to_fit;
        if (mx := max_limit) {
            used = tdMinF32(used, mx);
        }
        used = tdMaxF32(used, min_limit);
        used = tdMaxF32(used, floor_w);
    }

    return tdMaxF32(used, floor_w);
}

// ============================================================================
// SUBSYSTEM 3: Row Height, Rowspan & Vertical-Align Baseline (rows.rs + block.rs)
// ============================================================================

/// Block-size constraint for one visual table row.
pub struct RowTrackConstraint {
    size: f32 = 0.0,
    percent: f32? = null,
    constrained: bool = false,
    has_rowspan_start: bool = false,
    ascent: f32? = null,
    descent: f32 = 0.0,
    fallback_descent: f32? = null,
}

/// Block-size constraint for one visual table section (`thead`/`tbody`/`tfoot`).
pub struct SectionTrackConstraint {
    row_start: usize = 0,
    row_end: usize = 0,
    fixed: f32? = null,
    percent: f32? = null,
    is_body: bool = true,
    size: f32 = 0.0,
    kind: TableRowGroupKind = .RowGroup,
    group_id: u32 = 0,

    fn isEmpty(): bool {
        return _.row_end <= _.row_start;
    }
}

/// Block-size constraint for a cell spanning multiple rows (`rowspan > 1`).
pub struct RowspanTrackConstraint {
    row_start: usize = 0,
    row_end: usize = 0,
    size: f32 = 0.0,
    percent: f32? = null,
}

/// Computed vertical alignment result for one cell inside its resolved row span.
pub struct CellVerticalAlignmentResult {
    row_baseline: f32 = 0.0,
    content_y_offset: f32 = 0.0,
    cell_height: f32 = 0.0,
    content_height: f32 = 0.0,
    effective_baseline: f32? = null,
}

/// Total vertical extent of a slice of rows including inter-row border spacing.
fn tdRowExtent(rows: []const RowTrackConstraint, spacing: f32): f32 {
    if (rows.len == 0) {
        return 0.0;
    }
    let sum: f32 = 0.0;
    let i: usize = 0;
    while (i < rows.len) : (i += 1) {
        sum += rows[i].size;
    }
    return sum + tdFloatFromUsize(rows.len - 1) * tdSanitizeNonNegative(spacing);
}

/// Deterministic 1/64 CSS px LayoutUnit share distribution (Blink `table_layout_utils.cc`).
/// The rounding remainder is awarded to the last eligible track.
fn tdComputeShares64(
    allocator: std.mem.Allocator,
    extra: f32,
    weights: []const f32,
): std.ArrayListUnmanaged(f32)! {
    let out = std.ArrayListUnmanaged(f32).empty;
    errdefer out.deinit(allocator);

    if (weights.len == 0) {
        return out;
    }

    let sum: f32 = 0.0;
    let i: usize = 0;
    while (i < weights.len) : (i += 1) {
        sum += tdSanitizeNonNegative(weights[i]);
    }

    out.ensureTotalCapacity(allocator, weights.len)?;
    let remaining = extra;
    let j: usize = 0;
    while (j < weights.len) : (j += 1) {
        let value: f32 = 0.0;
        if (j + 1 == weights.len) {
            value = remaining;
        } else {
            const ratio: f32 = if (sum > 0.0)
                (tdSanitizeNonNegative(weights[j]) / sum)
            else
                (1.0 / tdFloatFromUsize(weights.len));
            value = tdFloorLayoutUnit(extra * ratio);
        }
        remaining -= value;
        out.appendAssumeCapacity(value);
    }
    return out;
}

fn tdGrowRows(
    allocator: std.mem.Allocator,
    rows: *[]RowTrackConstraint,
    indices: []const usize,
    extra: f32,
    proportional: bool,
)! {
    if (indices.len == 0 || extra <= 0.0) {
        return;
    }
    let weights = std.ArrayListUnmanaged(f32).empty;
    defer weights.deinit(allocator);
    weights.ensureTotalCapacity(allocator, indices.len)?;

    let i: usize = 0;
    while (i < indices.len) : (i += 1) {
        const idx = indices[i];
        const w: f32 = if (proportional) rows[idx].size else 1.0;
        weights.appendAssumeCapacity(w);
    }

    let deltas = tdComputeShares64(allocator, extra, weights.items)?;
    defer deltas.deinit(allocator);

    let j: usize = 0;
    while (j < indices.len && j < deltas.items.len) : (j += 1) {
        rows[indices[j]].size += deltas.items[j];
    }
}

fn tdRowIsConstrained(row: RowTrackConstraint, basis: f32?): bool {
    return row.constrained && (row.percent == null || basis != null);
}

/// Distribute excess block size `target - extent(rows, spacing)` into `rows`,
/// following Blink's `table_layout_utils.cc` priority order:
/// 1. Percentage row deficits (when `basis` is known)
/// 2. Rowspan origin rows (when `is_rowspan` is true)
/// 3. Unconstrained non-empty rows (proportional)
/// 4. Empty rows (last row if all empty during rowspan; auto-empty or all empty otherwise)
/// 5. All non-empty rows (proportional fallback)
pub fn distributeRows(
    allocator: std.mem.Allocator,
    rows: *[]RowTrackConstraint,
    target: f32,
    spacing: f32,
    basis: f32?,
    is_rowspan: bool,
)! {
    if (rows.len == 0) {
        return;
    }
    let extra = target - tdRowExtent(rows, spacing);
    if (extra <= 0.0) {
        return;
    }

    // Step 1: Resolve percentage deficits against `basis` if available.
    if (b := basis) {
        let eligible = std.ArrayListUnmanaged(usize).empty;
        defer eligible.deinit(allocator);
        let weights = std.ArrayListUnmanaged(f32).empty;
        defer weights.deinit(allocator);

        let total_deficit: f32 = 0.0;
        let i: usize = 0;
        while (i < rows.len) : (i += 1) {
            if (p := rows[i].percent) {
                const def = tdMaxF32(p * b - rows[i].size, 0.0);
                if (def > 0.0) {
                    eligible.append(allocator, i)?;
                    weights.append(allocator, def)?;
                    total_deficit += def;
                }
            }
        }

        if (total_deficit > 0.0) {
            const amount = tdMinF32(extra, total_deficit);
            let deltas = tdComputeShares64(allocator, amount, weights.items)?;
            defer deltas.deinit(allocator);
            let k: usize = 0;
            while (k < eligible.items.len && k < deltas.items.len) : (k += 1) {
                rows[eligible.items[k]].size += deltas.items[k];
            }
            extra -= amount;
        }
    }

    if (extra <= 0.0) {
        return;
    }

    // Step 2: During rowspan distribution, prefer rows that start another rowspan.
    if (is_rowspan && rows.len > 1) {
        let origins = std.ArrayListUnmanaged(usize).empty;
        defer origins.deinit(allocator);
        let i: usize = 1;
        while (i < rows.len) : (i += 1) {
            if (rows[i].has_rowspan_start) {
                origins.append(allocator, i)?;
            }
        }
        if (origins.items.len > 0) {
            tdGrowRows(allocator, rows, origins.items, extra, false)?;
            return;
        }
    }

    // Step 3: Unconstrained non-empty rows grow proportionally.
    let auto_nonempty = std.ArrayListUnmanaged(usize).empty;
    defer auto_nonempty.deinit(allocator);
    let i_an: usize = 0;
    while (i_an < rows.len) : (i_an += 1) {
        if (rows[i_an].size > 0.0 && !tdRowIsConstrained(rows[i_an], basis)) {
            auto_nonempty.append(allocator, i_an)?;
        }
    }
    if (auto_nonempty.items.len > 0) {
        tdGrowRows(allocator, rows, auto_nonempty.items, extra, true)?;
        return;
    }

    // Step 4: Empty rows.
    let empty_rows = std.ArrayListUnmanaged(usize).empty;
    defer empty_rows.deinit(allocator);
    let i_em: usize = 0;
    while (i_em < rows.len) : (i_em += 1) {
        if (rows[i_em].size == 0.0) {
            empty_rows.append(allocator, i_em)?;
        }
    }
    if (empty_rows.items.len > 0) {
        if (is_rowspan && empty_rows.items.len == rows.len) {
            const last_empty = empty_rows.items[empty_rows.items.len - 1];
            rows[last_empty].size += extra;
            return;
        }
        if (!is_rowspan) {
            let auto_empty = std.ArrayListUnmanaged(usize).empty;
            defer auto_empty.deinit(allocator);
            let ei: usize = 0;
            while (ei < empty_rows.items.len) : (ei += 1) {
                const r_idx = empty_rows.items[ei];
                if (!tdRowIsConstrained(rows[r_idx], basis)) {
                    auto_empty.append(allocator, r_idx)?;
                }
            }
            if (auto_empty.items.len > 0) {
                tdGrowRows(allocator, rows, auto_empty.items, extra, false)?;
            } else {
                tdGrowRows(allocator, rows, empty_rows.items, extra, false)?;
            }
            return;
        }
    }

    // Step 5: Fallback to all non-empty rows proportionally.
    let nonempty = std.ArrayListUnmanaged(usize).empty;
    defer nonempty.deinit(allocator);
    let i_ne: usize = 0;
    while (i_ne < rows.len) : (i_ne += 1) {
        if (rows[i_ne].size > 0.0) {
            nonempty.append(allocator, i_ne)?;
        }
    }
    if (nonempty.items.len > 0) {
        tdGrowRows(allocator, rows, nonempty.items, extra, true)?;
    } else if (rows.len > 0) {
        rows[rows.len - 1].size += extra;
    }
}

/// Comparison order for `RowspanTrackConstraint`:
/// - Same range: larger size first
/// - Nested range (`a` strictly inside `b`): inner range first
/// - Otherwise: ascending `row_start`
fn tdRowspanShouldComeBefore(a: RowspanTrackConstraint, b: RowspanTrackConstraint): bool {
    if (a.row_start == b.row_start && a.row_end == b.row_end) {
        return a.size > b.size;
    }
    if (a.row_start >= b.row_start && a.row_end <= b.row_end) {
        return true;
    }
    if (b.row_start >= a.row_start && b.row_end <= a.row_end) {
        return false;
    }
    return a.row_start < b.row_start;
}

fn tdSortRowspanConstraints(spans: *[]RowspanTrackConstraint) {
    let i: usize = 1;
    while (i < spans.len) : (i += 1) {
        const key = spans[i];
        let j = i;
        while (j > 0) {
            if (!tdRowspanShouldComeBefore(key, spans[j - 1])) {
                break;
            }
            spans[j] = spans[j - 1];
            j -= 1;
        }
        spans[j] = key;
    }
}

/// Establish content minimums for all rows and sections before resolving the
/// table's own explicit height:
/// 1. Enforce `row.size >= row.ascent + row.descent` for baseline-aligned cells.
/// 2. Clamp per-section row percentages to `1.0`.
/// 3. Sort and distribute `rowspan > 1` constraints (inner/shorter spans first).
/// 4. Distribute fixed section heights into their owning rows.
pub fn resolveRowMinimums(
    allocator: std.mem.Allocator,
    rows: *[]RowTrackConstraint,
    sections: *[]SectionTrackConstraint,
    spans: *[]RowspanTrackConstraint,
    spacing: f32,
)! {
    // Step 1: Apply baseline ascent + descent floor to each row.
    let ri: usize = 0;
    while (ri < rows.len) : (ri += 1) {
        let row = *rows[ri];
        let asc: f32 = 0.0;
        if (a := row.ascent) {
            asc = tdSanitizeNonNegative(a);
        }
        const baseline_h = asc + tdSanitizeNonNegative(row.descent);
        row.size = tdMaxF32(row.size, baseline_h);
    }

    // Step 2: Clamp cumulative row percentages within each section to 1.0.
    let si: usize = 0;
    while (si < sections.len) : (si += 1) {
        const sec = sections[si];
        let total: f32 = 0.0;
        let r = sec.row_start;
        while (r < sec.row_end && r < rows.len) : (r += 1) {
            if (p := rows[r].percent) {
                const clamped = tdMinF32(tdSanitizeNonNegative(p), tdMaxF32(1.0 - total, 0.0));
                rows[r].percent = clamped;
                total += clamped;
            }
        }
    }

    // Step 3: Sort and distribute rowspan constraints.
    tdSortRowspanConstraints(spans);
    let sp_i: usize = 0;
    while (sp_i < spans.len) : (sp_i += 1) {
        const sp = spans[sp_i];
        if (sp.row_start >= rows.len || sp.row_end <= sp.row_start) {
            continue;
        }
        let end_r = sp.row_end;
        if (end_r > rows.len) {
            end_r = rows.len;
        }
        let sub_rows = rows[sp.row_start..end_r];
        distributeRows(allocator, sub_rows, sp.size, spacing, null, true)?;
    }

    // Step 4: Resolve fixed section heights.
    let si2: usize = 0;
    while (si2 < sections.len) : (si2 += 1) {
        let sec = *sections[si2];
        if (sec.row_start < sec.row_end && sec.row_end <= rows.len) {
            let group_rows = rows[sec.row_start..sec.row_end];
            const min_ext = tdRowExtent(group_rows, spacing);
            if (fixed_h := sec.fixed) {
                if (fixed_h > min_ext) {
                    distributeRows(allocator, group_rows, fixed_h, spacing, fixed_h, false)?;
                }
            }
            const after_ext = tdRowExtent(group_rows, spacing);
            let fixed_floor: f32 = 0.0;
            if (fh := sec.fixed) {
                fixed_floor = tdSanitizeNonNegative(fh);
            }
            sec.size = tdMaxF32(after_ext, fixed_floor);
        } else {
            let fixed_floor_empty: f32 = 0.0;
            if (fh := sec.fixed) {
                fixed_floor_empty = tdSanitizeNonNegative(fh);
            }
            sec.size = fixed_floor_empty;
        }
    }
}

fn tdSectionPriorityRank(sec: SectionTrackConstraint): u8 {
    if (sec.percent != null) {
        return 2;
    }
    if (sec.fixed != null) {
        return 1;
    }
    return 0;
}

/// Distribute excess table block size across sections and then into rows.
/// `target` excludes outer borders/padding and outer cell spacing, but includes
/// inter-section border spacing between non-empty sections.
pub fn distributeTableHeight(
    allocator: std.mem.Allocator,
    rows: *[]RowTrackConstraint,
    sections: *[]SectionTrackConstraint,
    target: f32,
    spacing: f32,
)! {
    if (sections.len == 0) {
        return;
    }
    let nonempty_count: usize = 0;
    let i_ne: usize = 0;
    while (i_ne < sections.len) : (i_ne += 1) {
        if (!sections[i_ne].isEmpty()) {
            nonempty_count += 1;
        }
    }
    const inter_section_gaps: f32 = if (nonempty_count > 1)
        (tdFloatFromUsize(nonempty_count - 1) * tdSanitizeNonNegative(spacing))
    else
        0.0;
    const net_target = tdMaxF32(target - inter_section_gaps, 0.0);

    let current_sum: f32 = 0.0;
    let original_sizes = std.ArrayListUnmanaged(f32).empty;
    defer original_sizes.deinit(allocator);
    original_sizes.ensureTotalCapacity(allocator, sections.len)?;

    let i: usize = 0;
    while (i < sections.len) : (i += 1) {
        current_sum += sections[i].size;
        original_sizes.appendAssumeCapacity(sections[i].size);
    }

    let extra = net_target - current_sum;
    if (extra <= 0.0) {
        return;
    }

    // Step 1: Satisfy section percentage deficits first.
    let pct_eligible = std.ArrayListUnmanaged(usize).empty;
    defer pct_eligible.deinit(allocator);
    let pct_weights = std.ArrayListUnmanaged(f32).empty;
    defer pct_weights.deinit(allocator);

    let total_deficit: f32 = 0.0;
    let di: usize = 0;
    while (di < sections.len) : (di += 1) {
        if (p := sections[di].percent) {
            const def = tdMaxF32(p * net_target - sections[di].size, 0.0);
            if (def > 0.0) {
                pct_eligible.append(allocator, di)?;
                pct_weights.append(allocator, def)?;
                total_deficit += def;
            }
        }
    }
    if (total_deficit > 0.0) {
        const amount = tdMinF32(extra, total_deficit);
        let deltas = tdComputeShares64(allocator, amount, pct_weights.items)?;
        defer deltas.deinit(allocator);
        let k: usize = 0;
        while (k < pct_eligible.items.len && k < deltas.items.len) : (k += 1) {
            sections[pct_eligible.items[k]].size += deltas.items[k];
        }
        extra -= amount;
    }

    // Step 2: Remaining height goes to body sections (if any exist) at lowest
    // priority rank (`auto=0 < fixed=1 < percent=2`).
    if (extra > 0.0) {
        let has_body = false;
        let bi: usize = 0;
        while (bi < sections.len) : (bi += 1) {
            if (sections[bi].is_body) {
                has_body = true;
                break;
            }
        }

        let best_rank: u8 = 255;
        let ri: usize = 0;
        while (ri < sections.len) : (ri += 1) {
            if (!has_body || sections[ri].is_body) {
                const rank = tdSectionPriorityRank(sections[ri]);
                if (rank < best_rank) {
                    best_rank = rank;
                }
            }
        }

        let eligible = std.ArrayListUnmanaged(usize).empty;
        defer eligible.deinit(allocator);
        let weights = std.ArrayListUnmanaged(f32).empty;
        defer weights.deinit(allocator);

        let ei: usize = 0;
        while (ei < sections.len) : (ei += 1) {
            if ((!has_body || sections[ei].is_body) && tdSectionPriorityRank(sections[ei]) == best_rank) {
                eligible.append(allocator, ei)?;
                weights.append(allocator, sections[ei].size)?;
            }
        }

        if (eligible.items.len > 0) {
            let deltas = tdComputeShares64(allocator, extra, weights.items)?;
            defer deltas.deinit(allocator);
            let k: usize = 0;
            while (k < eligible.items.len && k < deltas.items.len) : (k += 1) {
                sections[eligible.items[k]].size += deltas.items[k];
            }
        }
    }

    // Step 3: Propagate any section growth down into its rows.
    let si: usize = 0;
    while (si < sections.len) : (si += 1) {
        const sec = sections[si];
        if (sec.size > original_sizes.items[si] && sec.row_start < sec.row_end && sec.row_end <= rows.len) {
            let sub_rows = rows[sec.row_start..sec.row_end];
            distributeRows(allocator, sub_rows, sec.size, spacing, sec.size, false)?;
        }
    }
}

/// Computes `content_y_offset` for one cell given its `vertical-align`,
/// resolved cell outer height, top/bottom insets, content height, cell baseline,
/// and the row's shared baseline (`row_baseline`).
pub fn computeCellVerticalAlignment(
    vertical_align: CellVerticalAlign,
    cell_height: f32,
    top_inset: f32,
    bottom_inset: f32,
    natural_content_height: f32,
    cell_baseline: f32?,
    row_baseline: f32,
): CellVerticalAlignmentResult {
    const inner_h = tdMaxF32(cell_height - top_inset - bottom_inset, 0.0);
    const content_h = tdSanitizeNonNegative(natural_content_height);
    let offset: f32 = 0.0;
    let eff_baseline: f32? = cell_baseline;

    switch (vertical_align) {
        .Top => {
            offset = 0.0;
        },
        .Baseline => {
            if (cb := cell_baseline) {
                const raw_shift = row_baseline - cb;
                offset = tdMaxF32(raw_shift, 0.0);
                eff_baseline = cb + offset;
            } else {
                offset = 0.0;
            }
        },
        .Middle => {
            offset = tdMaxF32((inner_h - content_h) * 0.5, 0.0);
            if (cb := cell_baseline) {
                eff_baseline = cb + offset;
            }
        },
        .Bottom => {
            offset = tdMaxF32(inner_h - content_h, 0.0);
            if (cb := cell_baseline) {
                eff_baseline = cb + offset;
            }
        },
    }

    return CellVerticalAlignmentResult{
        row_baseline: row_baseline,
        content_y_offset: offset,
        cell_height: cell_height,
        content_height: content_h,
        effective_baseline: eff_baseline,
    };
}

// ============================================================================
// SUBSYSTEM 4: 6-Layer Collapsed Border Grid Solver (table/collapsed_borders.rs)
// ============================================================================

/// Style precedence per CSS 2.1 §17.6.2.1:
/// `hidden > double > solid > dashed > dotted > none`.
fn tdBorderStylePriority(style: stylo.BorderStyleKind): u8 {
    switch (style) {
        .None => return 0,
        .Dotted => return 4,
        .Dashed => return 5,
        .Solid => return 6,
        .Double => return 7,
        .Hidden => return 8,
    }
}

/// Constructs a `CollapsedWinningEdge` with sanitized width and explicit CSS
/// 2.1 §17.6.2.1 origin priority (`table=0 < colgroup=1 < col=2 < rowgroup=3 < row=4 < cell=5`).
fn tdPrepareWinningEdge(
    raw: TableBorderEdge,
    origin_priority: u8,
    box_order: u32,
): CollapsedWinningEdge {
    const clean_w = tdSanitizeNonNegative(raw.width);
    const tagged = TableBorderEdge{
        width: clean_w,
        style: raw.style,
        color: raw.color,
        origin_priority: origin_priority,
    };
    return CollapsedWinningEdge{
        edge: tagged,
        box_order: box_order,
    };
}

/// Merges a candidate `CollapsedWinningEdge` into a grid `CollapsedEdgeSlot`
/// using `resolveCollapsedBorderConflict` from `./table_layout.cp`.
/// `DoNotFill` slots (interior of spanning cells) are never overwritten by
/// lower-priority row/column/table layers.
fn tdMergeEdgeSlot(slot: *CollapsedEdgeSlot, source: CollapsedWinningEdge) {
    if (slot.state == .DoNotFill) {
        return;
    }
    if (slot.state == .Empty) {
        slot.state = .Winner;
        slot.winner = source;
        return;
    }

    const current = slot.winner;
    const resolved = resolveCollapsedBorderConflict(current.edge, source.edge);

    // Determine whether `source` replaced `current`.
    const replaced = tdEdgeReplaced(current.edge, source.edge, resolved);
    if (replaced) {
        slot.winner = CollapsedWinningEdge{
            edge: resolved,
            box_order: source.box_order,
        };
    } else {
        slot.winner = CollapsedWinningEdge{
            edge: resolved,
            box_order: current.box_order,
        };
    }
}

fn tdEdgeReplaced(current: TableBorderEdge, candidate: TableBorderEdge, winner: TableBorderEdge): bool {
    if (candidate.style == .Hidden && current.style != .Hidden) {
        return true;
    }
    if (current.style == .Hidden) {
        return false;
    }
    if (current.style == .None && candidate.style != .None) {
        return true;
    }
    if (candidate.style == .None) {
        return false;
    }
    const cw = tdSanitizeNonNegative(current.width);
    const nw = tdSanitizeNonNegative(candidate.width);
    if (nw > cw) {
        return true;
    }
    if (cw > nw) {
        return false;
    }
    const csp = tdBorderStylePriority(current.style);
    const nsp = tdBorderStylePriority(candidate.style);
    if (nsp > csp) {
        return true;
    }
    if (csp > nsp) {
        return false;
    }
    if (candidate.origin_priority > current.origin_priority) {
        return true;
    }
    if (winner.origin_priority == candidate.origin_priority && candidate.origin_priority != current.origin_priority) {
        return true;
    }
    return false;
}

/// Compares two winning edges at a grid intersection joint to decide which
/// segment extends across the corner (Blink `CompareBordersForPaint`).
/// Returns `1` if `lhs` wins, `-1` if `rhs` wins, `0` on tie.
fn tdCompareForPaint(lhs: CollapsedWinningEdge?, rhs: CollapsedWinningEdge?): i8 {
    let lhs_paints = false;
    if (l := lhs) {
        lhs_paints = l.canPaint();
    }
    let rhs_paints = false;
    if (r := rhs) {
        rhs_paints = r.canPaint();
    }
    if (lhs_paints && !rhs_paints) {
        return 1;
    }
    if (!lhs_paints && rhs_paints) {
        return -1;
    }
    if (!lhs_paints && !rhs_paints) {
        return 0;
    }

    if (l := lhs) {
        if (r := rhs) {
            const lw = l.width();
            const rw = r.width();
            if (lw != rw) {
                return if (lw > rw) 1 else -1;
            }
            const lsp = tdBorderStylePriority(l.edge.style);
            const rsp = tdBorderStylePriority(r.edge.style);
            if (lsp != rsp) {
                return if (lsp > rsp) 1 else -1;
            }
            if (l.edge.origin_priority != r.edge.origin_priority) {
                return if (l.edge.origin_priority > r.edge.origin_priority) 1 else -1;
            }
            if (l.box_order < r.box_order) {
                return 1;
            }
            if (l.box_order > r.box_order) {
                return -1;
            }
        }
    }
    return 0;
}

/// Solves the 6-layer CSS 2.1 §17.6.2.1 collapsed border conflict grid.
/// Merges all 6 layers in CSS priority order (`table -> colgroup -> col -> rowgroup -> row -> cell`),
/// with `BORDER_ORIGIN_*` priorities ensuring `cell > row > rowgroup > col > colgroup > table`,
/// and marks spanned-cell interior edges as `DoNotFill` so lower layers never bleed inside a
/// `colspan > 1` or `rowspan > 1` cell.
pub fn solveCollapsedBorders(
    allocator: std.mem.Allocator,
    structure: DeepTableStructure,
    source_rows: []const DeepTableRowSpec,
    source_cols: []const TableColSpec,
    cfg: DeepTableConfig,
): CollapsedBorderGrid! {
    const num_rows = structure.rowCount();
    const num_cols = structure.column_count;
    let grid = CollapsedBorderGrid.init(allocator, num_rows, num_cols)?;
    errdefer grid.deinit();

    if (num_rows == 0 || num_cols == 0) {
        grid.outer_half_widths = EdgeSizes.zero();
        return grid;
    }

    let box_order: u32 = 0;

    // Layer 1 (highest priority): Cells (`BORDER_ORIGIN_CELL = 5`).
    // Merge cells first so spanned cell interiors can be marked `DoNotFill`
    // before lower-priority layers are applied, and equal-precedence cell
    // ties retain the earlier cell in visual order (Blink contract).
    let ci: usize = 0;
    while (ci < structure.cells.items.len) : (ci += 1) {
        const placed = structure.cells.items[ci];
        if (placed.source_row >= source_rows.len) {
            continue;
        }
        const src_row = source_rows[placed.source_row];
        if (placed.source_cell >= src_row.cells.len) {
            continue;
        }
        const cspec = src_row.cells[placed.source_cell];
        box_order += 1;
        grid.mergeBox(
            placed.visual_row,
            placed.col,
            placed.row_span,
            placed.col_span,
            cspec.border_top,
            cspec.border_right,
            cspec.border_bottom,
            cspec.border_left,
            BORDER_ORIGIN_CELL,
            box_order,
        );
        if (placed.row_span > 1 || placed.col_span > 1) {
            grid.markSpannedCellInterior(placed.visual_row, placed.col, placed.row_span, placed.col_span);
        }
    }

    // Layer 2: Rows (`BORDER_ORIGIN_ROW = 4`).
    let ri: usize = 0;
    while (ri < structure.rows.items.len) : (ri += 1) {
        const vrow = structure.rows.items[ri];
        if (vrow.source_row >= source_rows.len) {
            continue;
        }
        const rspec = source_rows[vrow.source_row];
        box_order += 1;
        grid.mergeBox(
            vrow.visual_row,
            0,
            1,
            num_cols,
            rspec.border_top,
            rspec.border_right,
            rspec.border_bottom,
            rspec.border_left,
            BORDER_ORIGIN_ROW,
            box_order,
        );
    }

    // Layer 3: Row Groups (`BORDER_ORIGIN_ROW_GROUP = 3`).
    let si: usize = 0;
    while (si < structure.sections.items.len) : (si += 1) {
        const sec = structure.sections.items[si];
        const sec_rows = sec.rowCount();
        if (sec_rows == 0) {
            continue;
        }
        box_order += 1;
        grid.mergeBox(
            sec.row_start,
            0,
            sec_rows,
            num_cols,
            sec.border_top,
            sec.border_right,
            sec.border_bottom,
            sec.border_left,
            BORDER_ORIGIN_ROW_GROUP,
            box_order,
        );
    }

    // Layer 4: Columns (`BORDER_ORIGIN_COL = 2`).
    box_order += 1;
    const col_order = box_order;
    let coli: usize = 0;
    while (coli < structure.columns.items.len) : (coli += 1) {
        const col_box = structure.columns.items[coli];
        if (col_box.is_colgroup || col_box.source_index >= source_cols.len) {
            continue;
        }
        const cspec = source_cols[col_box.source_index];
        let off: usize = 0;
        while (off < col_box.span) : (off += 1) {
            grid.mergeBox(
                0,
                col_box.start_col + off,
                num_rows,
                1,
                cspec.border_top,
                cspec.border_right,
                cspec.border_bottom,
                cspec.border_left,
                BORDER_ORIGIN_COL,
                col_order,
            );
        }
    }

    // Layer 5: Column Groups (`BORDER_ORIGIN_COL_GROUP = 1`).
    box_order += 1;
    const colgroup_order = box_order;
    let cgi: usize = 0;
    while (cgi < structure.column_groups.items.len) : (cgi += 1) {
        const cg = structure.column_groups.items[cgi];
        const cg_span = cg.span();
        if (cg_span == 0 || cg.source_index >= source_cols.len) {
            continue;
        }
        const cgspec = source_cols[cg.source_index];
        const top_e = if (cgspec.is_colgroup && cgspec.group_border_top.style == .None) cgspec.border_top else cgspec.group_border_top;
        const right_e = if (cgspec.is_colgroup && cgspec.group_border_right.style == .None) cgspec.border_right else cgspec.group_border_right;
        const bottom_e = if (cgspec.is_colgroup && cgspec.group_border_bottom.style == .None) cgspec.border_bottom else cgspec.group_border_bottom;
        const left_e = if (cgspec.is_colgroup && cgspec.group_border_left.style == .None) cgspec.border_left else cgspec.group_border_left;
        grid.mergeBox(
            0,
            cg.start_col,
            num_rows,
            cg_span,
            top_e,
            right_e,
            bottom_e,
            left_e,
            BORDER_ORIGIN_COL_GROUP,
            colgroup_order,
        );
    }

    // Layer 6 (lowest priority): Table (`BORDER_ORIGIN_TABLE = 0`).
    box_order += 1;
    grid.mergeBox(
        0,
        0,
        num_rows,
        num_cols,
        cfg.border_top,
        cfg.border_right,
        cfg.border_bottom,
        cfg.border_left,
        BORDER_ORIGIN_TABLE,
        box_order,
    );

    grid.outer_half_widths = grid.tableStrut();
    return grid;
}

// ============================================================================
// SUBSYSTEM 5: Captions, Intrinsic Probes & Unified `layoutDeepTable` Pipeline
// ============================================================================

/// Aggregate caption inline metrics used to couple caption widths with the grid.
pub struct CaptionInlineMetrics {
    min_w: f32 = 0.0,
    max_w: f32 = 0.0,
    top_count: usize = 0,
    bottom_count: usize = 0,
}

/// Computes `caption_min_w` and `caption_max_w` across all captions.
pub fn computeCaptionInlineMetrics(captions: []const TableCaptionSpec): CaptionInlineMetrics {
    let min_w: f32 = 0.0;
    let max_w: f32 = 0.0;
    let top_count: usize = 0;
    let bottom_count: usize = 0;

    let i: usize = 0;
    while (i < captions.len) : (i += 1) {
        const cap = captions[i];
        min_w = tdMaxF32(min_w, cap.outerMinWidth());
        max_w = tdMaxF32(max_w, cap.outerMaxWidth());
        if (cap.side.isTop()) {
            top_count += 1;
        } else {
            bottom_count += 1;
        }
    }
    return CaptionInlineMetrics{
        min_w: min_w,
        max_w: max_w,
        top_count: top_count,
        bottom_count: bottom_count,
    };
}

/// Lays out all captions on one side (`Top` or `Bottom`), stacking them
/// vertically starting at `start_y` within `table_width`.
/// Returns total vertical height consumed by captions on this side.
fn tdLayoutCaptionsSide(
    allocator: std.mem.Allocator,
    captions: []const TableCaptionSpec,
    side: TableCaptionSide,
    table_width: f32,
    start_y: f32,
    out: *std.ArrayListUnmanaged(DeepTableCaptionLayout),
): f32! {
    let y = start_y;
    let i: usize = 0;
    while (i < captions.len) : (i += 1) {
        const cap = captions[i];
        if (cap.side != side) {
            continue;
        }
        const m_top = tdSanitizeNonNegative(cap.margin.top);
        const m_right = tdSanitizeNonNegative(cap.margin.right);
        const m_bottom = tdSanitizeNonNegative(cap.margin.bottom);
        const m_left = tdSanitizeNonNegative(cap.margin.left);

        y += m_top;
        const cap_w = tdMaxF32(table_width - m_left - m_right, 0.0);
        const cap_h = cap.outerHeight();
        out.append(allocator, DeepTableCaptionLayout{
            box_id: cap.box_id,
            dom_node: cap.dom_node,
            side: cap.side,
            rect: LayoutRect.new(m_left, y, cap_w, cap_h),
            margin: EdgeSizes{
                top: m_top,
                right: m_right,
                bottom: m_bottom,
                left: m_left,
            },
        })?;
        y += cap_h + m_bottom;
    }
    return y - start_y;
}

/// Resolves the table's explicit block target height (border-box), honoring
/// `explicit_height`, `min_height`, `max_height`, and `is_border_box`.
fn tdResolveExplicitBlockTarget(
    cfg: DeepTableConfig,
    outer_border_block: f32,
): f32 {
    const pad_block = cfg.tablePaddingBlock();
    const border_pad = outer_border_block + pad_block;

    let target: f32? = null;
    if (eh := cfg.explicit_height) {
        const raw = tdSanitizeNonNegative(eh);
        target = if (cfg.is_border_box) raw else (raw + border_pad);
    }

    let min_h: f32 = 0.0;
    if (mh := cfg.min_height) {
        const raw_min = tdSanitizeNonNegative(mh);
        min_h = if (cfg.is_border_box) raw_min else (raw_min + border_pad);
    }

    let max_h: f32? = null;
    if (xh := cfg.max_height) {
        const raw_max = tdSanitizeNonNegative(xh);
        max_h = if (cfg.is_border_box) raw_max else (raw_max + border_pad);
    }

    let resolved: f32 = 0.0;
    if (t := target) {
        resolved = t;
        if (mx := max_h) {
            resolved = tdMinF32(resolved, mx);
        }
    }
    return tdMaxF32(resolved, min_h);
}

/// Standalone intrinsic inline-size probe (`min_content` / `max_content`) for
/// parent formatting contexts sizing a table without running full block layout.
pub fn computeDeepTableIntrinsicInlineSizes(
    allocator: std.mem.Allocator,
    rows: []const DeepTableRowSpec,
    cols: []const TableColSpec,
    captions: []const TableCaptionSpec,
    cfg: DeepTableConfig,
): TableIntrinsicInlineSizes! {
    let structure = buildDeepTableStructure(allocator, rows, cols)?;
    defer structure.deinit();

    let collapsed = CollapsedBorderGrid.initEmpty(allocator);
    defer collapsed.deinit();

    let outer_border_insets = cfg.separateBorderInsets();
    if (cfg.border_collapse) {
        collapsed.deinit();
        collapsed = solveCollapsedBorders(allocator, structure, rows, cols, cfg)?;
        outer_border_insets = collapsed.outer_half_widths;
    }

    let col_constraints = buildAuthoredColumnConstraints(allocator, structure, cols)?;
    defer col_constraints.deinit(allocator);

    const num_cols = structure.column_count;
    const mode = cfg.layoutMode();
    const spacing_x = cfg.effectiveSpacingX();

    let single_cells = std.ArrayListUnmanaged(CellInlineConstraint).empty;
    defer single_cells.deinit(allocator);
    let single_present = std.ArrayListUnmanaged(bool).empty;
    defer single_present.deinit(allocator);
    let cell_spans = std.ArrayListUnmanaged(CellSpanConstraint).empty;
    defer cell_spans.deinit(allocator);

    single_cells.ensureTotalCapacity(allocator, num_cols)?;
    single_present.ensureTotalCapacity(allocator, num_cols)?;
    let init_c: usize = 0;
    while (init_c < num_cols) : (init_c += 1) {
        single_cells.appendAssumeCapacity(CellInlineConstraint.auto());
        single_present.appendAssumeCapacity(false);
    }

    const first_range = structure.firstRowCellRange();
    const cell_limit = if (mode.isFixed()) first_range.end else structure.cells.items.len;
    const cell_begin = if (mode.isFixed()) first_range.start else @as(usize, 0);

    let ci = cell_begin;
    while (ci < cell_limit) : (ci += 1) {
        const placed = structure.cells.items[ci];
        if (placed.source_row >= rows.len) {
            continue;
        }
        const src_row = rows[placed.source_row];
        if (placed.source_cell >= src_row.cells.len) {
            continue;
        }
        const cspec = src_row.cells[placed.source_cell];
        const strut = if (cfg.border_collapse)
            collapsed.rangeStrut(placed.visual_row, placed.col, placed.row_span, placed.col_span)
        else
            EdgeSizes.zero();
        const cc = buildCellInlineConstraint(cspec, strut, cfg.border_collapse, mode);

        if (placed.col_span <= 1) {
            if (placed.col < num_cols) {
                if (!single_present.items[placed.col]) {
                    single_cells.items[placed.col] = cc;
                    single_present.items[placed.col] = true;
                } else {
                    let cur = *single_cells.items[placed.col];
                    cur.encompass(cc);
                }
            }
        } else {
            cell_spans.append(allocator, CellSpanConstraint{
                start_col: placed.col,
                span: placed.col_span,
                cell: cc,
            })?;
        }
    }

    applyCellConstraints(
        allocator,
        *col_constraints,
        single_cells.items,
        single_present.items,
        cell_spans.items,
        spacing_x,
        mode,
    )?;

    const total_spacing_x = if (num_cols > 0) (spacing_x * tdFloatFromUsize(num_cols + 1)) else 0.0;
    const outer_border_h = outer_border_insets.left + outer_border_insets.right;
    const undistributable = total_spacing_x + cfg.tablePaddingInline() + outer_border_h;
    const grid_mm = computeGridInlineMinMax(col_constraints.items, undistributable, mode);
    const cap_metrics = computeCaptionInlineMetrics(captions);
    return TableIntrinsicInlineSizes.fromGrid(
        grid_mm,
        mode,
        cfg.explicit_width_is_percent,
        cap_metrics.min_w,
        cap_metrics.max_w,
    );
}

/// Computes `visibility: collapse` flags per column track from `<col>` specs.
fn tdBuildCollapsedColumnMask(
    allocator: std.mem.Allocator,
    structure: DeepTableStructure,
    source_cols: []const TableColSpec,
): std.ArrayListUnmanaged(bool)! {
    let mask = std.ArrayListUnmanaged(bool).empty;
    errdefer mask.deinit(allocator);

    mask.ensureTotalCapacity(allocator, structure.column_count)?;
    let i: usize = 0;
    while (i < structure.column_count) : (i += 1) {
        mask.appendAssumeCapacity(false);
    }

    let ci: usize = 0;
    while (ci < structure.columns.items.len) : (ci += 1) {
        const col_box = structure.columns.items[ci];
        if (col_box.source_index >= source_cols.len) {
            continue;
        }
        if (!source_cols[col_box.source_index].visibility_collapse) {
            continue;
        }
        const end_col = col_box.endCol();
        let t = col_box.start_col;
        while (t < end_col && t < mask.items.len) : (t += 1) {
            mask.items[t] = true;
        }
    }
    return mask;
}

/// Unified CSS Tables 3 deep layout entry point.
/// Executes the complete 10-stage pipeline:
/// 1. CSS 2.1 §17.2 section reordering (`thead` -> `tbody`s -> `tfoot`) & per-row-group slot grid.
/// 2. 6-layer collapsed border grid resolution (`table -> colgroup -> col -> rowgroup -> row -> cell`).
/// 3. Authored column & cell inline constraint collection + 4-tier `colspan` distribution.
/// 4. `GRID_MIN`/`GRID_MAX`, caption width coupling (`table_w = max(grid_min_w, caption_min_w)`).
/// 5. Column track distribution (`table-layout: fixed` or CSS Tables 3 four-guess `auto`).
/// 6. Row, section, rowspan, and baseline ascent/descent block constraint collection.
/// 7. Row minimum resolution, nested rowspan distribution, and table/section height distribution.
/// 8. Top & bottom `<caption>` layout and final table wrapper dimensions.
/// 9. Per-row shared baseline computation and per-cell `vertical-align` `content_y_offset`.
/// 10. Structural box geometry projection (rows, sections, columns, cells) & joint-adjusted borders.
pub fn layoutDeepTable(
    allocator: std.mem.Allocator,
    rows: []const DeepTableRowSpec,
    cols: []const TableColSpec,
    captions: []const TableCaptionSpec,
    cfg: DeepTableConfig,
): DeepTableResult! {
    let result = DeepTableResult{
        allocator: allocator,
        collapsed_grid: CollapsedBorderGrid.initEmpty(allocator),
    };
    errdefer result.deinit();

    // ------------------------------------------------------------------------
    // Stage 1: Visual Section Reordering & Per-Row-Group Slot Grid
    // ------------------------------------------------------------------------
    let structure = buildDeepTableStructure(allocator, rows, cols)?;
    defer structure.deinit();

    const num_rows = structure.rowCount();
    const num_cols = structure.column_count;
    result.num_rows = @intCast(num_rows);
    result.num_cols = @intCast(num_cols);

    // ------------------------------------------------------------------------
    // Stage 2: 6-Layer Collapsed Border Grid Resolution
    // ------------------------------------------------------------------------
    let outer_border_insets = cfg.separateBorderInsets();
    if (cfg.border_collapse) {
        result.collapsed_grid.deinit();
        result.collapsed_grid = solveCollapsedBorders(allocator, structure, rows, cols, cfg)?;
        outer_border_insets = result.collapsed_grid.outer_half_widths;
    }
    result.outer_border_half_widths = outer_border_insets;

    // ------------------------------------------------------------------------
    // Stage 3: Column & Cell Inline Constraints + 4-Tier Colspan Distribution
    // ------------------------------------------------------------------------
    const mode = cfg.layoutMode();
    const spacing_x = cfg.effectiveSpacingX();
    const spacing_y = cfg.effectiveSpacingY();

    let col_constraints = buildAuthoredColumnConstraints(allocator, structure, cols)?;
    defer col_constraints.deinit(allocator);

    let single_cells = std.ArrayListUnmanaged(CellInlineConstraint).empty;
    defer single_cells.deinit(allocator);
    let single_present = std.ArrayListUnmanaged(bool).empty;
    defer single_present.deinit(allocator);
    let cell_spans = std.ArrayListUnmanaged(CellSpanConstraint).empty;
    defer cell_spans.deinit(allocator);

    single_cells.ensureTotalCapacity(allocator, num_cols)?;
    single_present.ensureTotalCapacity(allocator, num_cols)?;
    let init_c: usize = 0;
    while (init_c < num_cols) : (init_c += 1) {
        single_cells.appendAssumeCapacity(CellInlineConstraint.auto());
        single_present.appendAssumeCapacity(false);
    }

    const first_range = structure.firstRowCellRange();
    const cell_begin = if (mode.isFixed()) first_range.start else @as(usize, 0);
    const cell_limit = if (mode.isFixed()) first_range.end else structure.cells.items.len;

    let ci: usize = cell_begin;
    while (ci < cell_limit) : (ci += 1) {
        const placed = structure.cells.items[ci];
        if (placed.source_row >= rows.len) {
            continue;
        }
        const src_row = rows[placed.source_row];
        if (placed.source_cell >= src_row.cells.len) {
            continue;
        }
        const cspec = src_row.cells[placed.source_cell];
        const strut = if (cfg.border_collapse)
            result.collapsed_grid.rangeStrut(placed.visual_row, placed.col, placed.row_span, placed.col_span)
        else
            EdgeSizes.zero();
        const cc = buildCellInlineConstraint(cspec, strut, cfg.border_collapse, mode);

        if (placed.col_span <= 1) {
            if (placed.col < num_cols) {
                if (!single_present.items[placed.col]) {
                    single_cells.items[placed.col] = cc;
                    single_present.items[placed.col] = true;
                } else {
                    let cur = *single_cells.items[placed.col];
                    cur.encompass(cc);
                }
            }
        } else {
            cell_spans.append(allocator, CellSpanConstraint{
                start_col: placed.col,
                span: placed.col_span,
                cell: cc,
            })?;
        }
    }

    applyCellConstraints(
        allocator,
        *col_constraints,
        single_cells.items,
        single_present.items,
        cell_spans.items,
        spacing_x,
        mode,
    )?;

    // ------------------------------------------------------------------------
    // Stage 4: GRID_MIN/GRID_MAX & Caption-Coupled Table Inline Size
    // ------------------------------------------------------------------------
    const total_spacing_x: f32 = if (num_cols > 0) (spacing_x * tdFloatFromUsize(num_cols + 1)) else 0.0;
    const outer_border_h = outer_border_insets.left + outer_border_insets.right;
    const pad_h = cfg.tablePaddingInline();
    const undistributable_x = total_spacing_x + pad_h + outer_border_h;

    const grid_mm = computeGridInlineMinMax(col_constraints.items, undistributable_x, mode);
    const cap_metrics = computeCaptionInlineMetrics(captions);
    result.intrinsic_inline = TableIntrinsicInlineSizes.fromGrid(
        grid_mm,
        mode,
        cfg.explicit_width_is_percent,
        cap_metrics.min_w,
        cap_metrics.max_w,
    );

    const used_table_w = resolveTableUsedInlineSize(grid_mm, cap_metrics.min_w, cfg, outer_border_h);
    const assignable_w = tdMaxF32(used_table_w - undistributable_x, 0.0);

    // ------------------------------------------------------------------------
    // Stage 5: Column Width Distribution & Track Line Positions
    // ------------------------------------------------------------------------
    if (mode.isFixed()) {
        let fixed_widths = distributeFixedColumns(allocator, assignable_w, col_constraints.items)?;
        result.col_widths.deinit(allocator);
        result.col_widths = fixed_widths;
    } else {
        let auto_widths = distributeAutoColumns(allocator, assignable_w, col_constraints.items, .Constrained)?;
        result.col_widths.deinit(allocator);
        result.col_widths = auto_widths;
    }

    // Apply `visibility: collapse` on columns (CSS 2.1 §17.5.5: zero width after sizing).
    let collapsed_cols = tdBuildCollapsedColumnMask(allocator, structure, cols)?;
    defer collapsed_cols.deinit(allocator);

    let sum_col_w: f32 = 0.0;
    let cw_i: usize = 0;
    while (cw_i < result.col_widths.items.len) : (cw_i += 1) {
        if (cw_i < collapsed_cols.items.len && collapsed_cols.items[cw_i]) {
            result.col_widths.items[cw_i] = 0.0;
        }
        sum_col_w += result.col_widths.items[cw_i];
    }

    const actual_grid_w = tdMaxF32(sum_col_w + undistributable_x, cap_metrics.min_w);
    result.grid_width = actual_grid_w;
    result.table_width = tdMaxF32(used_table_w, actual_grid_w);

    // Build column grid lines (length `num_cols + 1`).
    // In collapsed-border mode, line 0 sits at `outer_border_insets.left` (center of outer left border).
    // In separate-border mode, line 0 sits at `border.left + padding.left + spacing_x`.
    result.col_positions.ensureTotalCapacity(allocator, num_cols + 1)?;
    const grid_content_start_x = if (cfg.border_collapse)
        outer_border_insets.left
    else
        (outer_border_insets.left + tdSanitizeNonNegative(cfg.padding.left) + spacing_x);

    if (!cfg.rtl) {
        let cursor_x = grid_content_start_x;
        result.col_positions.appendAssumeCapacity(cursor_x);
        let c_idx: usize = 0;
        while (c_idx < num_cols) : (c_idx += 1) {
            cursor_x += result.col_widths.items[c_idx];
            if (c_idx + 1 < num_cols) {
                cursor_x += spacing_x;
            }
            result.col_positions.appendAssumeCapacity(cursor_x);
        }
    } else {
        // Right-to-left column ordering: column 0 is rightmost.
        let total_tracks_w = sum_col_w;
        if (num_cols > 1) {
            total_tracks_w += spacing_x * tdFloatFromUsize(num_cols - 1);
        }
        let cursor_x = grid_content_start_x + total_tracks_w;
        result.col_positions.appendAssumeCapacity(cursor_x);
        let c_idx: usize = 0;
        while (c_idx < num_cols) : (c_idx += 1) {
            cursor_x -= result.col_widths.items[c_idx];
            if (c_idx + 1 < num_cols) {
                cursor_x -= spacing_x;
            }
            result.col_positions.appendAssumeCapacity(cursor_x);
        }
    }

    // ------------------------------------------------------------------------
    // Stage 6: Row, Section, Rowspan & Baseline Block Constraint Collection
    // ------------------------------------------------------------------------
    let row_constraints = std.ArrayListUnmanaged(RowTrackConstraint).empty;
    defer row_constraints.deinit(allocator);
    row_constraints.ensureTotalCapacity(allocator, num_rows)?;

    let r_init: usize = 0;
    while (r_init < num_rows) : (r_init += 1) {
        const vrow = structure.rows.items[r_init];
        let r_fixed: f32 = 0.0;
        let has_r_fixed = false;
        if (fh := vrow.fixed_height) {
            r_fixed = tdSanitizeNonNegative(fh);
            has_r_fixed = true;
        }
        let r_pct: f32? = null;
        if (ph := vrow.percent_height) {
            r_pct = tdNormalizePercentRatio(ph);
        }
        row_constraints.appendAssumeCapacity(RowTrackConstraint{
            size: r_fixed,
            percent: r_pct,
            constrained: has_r_fixed || r_pct != null,
            has_rowspan_start: false,
            ascent: null,
            descent: 0.0,
            fallback_descent: null,
        });
    }

    let section_constraints = std.ArrayListUnmanaged(SectionTrackConstraint).empty;
    defer section_constraints.deinit(allocator);
    section_constraints.ensureTotalCapacity(allocator, structure.sections.items.len)?;

    let s_init: usize = 0;
    while (s_init < structure.sections.items.len) : (s_init += 1) {
        const sec = structure.sections.items[s_init];
        let s_fixed: f32? = null;
        if (fh := sec.fixed_height) {
            s_fixed = tdSanitizeNonNegative(fh);
        }
        let s_pct: f32? = null;
        if (ph := sec.percent_height) {
            s_pct = tdNormalizePercentRatio(ph);
        }
        section_constraints.appendAssumeCapacity(SectionTrackConstraint{
            row_start: sec.row_start,
            row_end: sec.row_end,
            fixed: s_fixed,
            percent: s_pct,
            is_body: sec.is_body,
            size: 0.0,
            kind: sec.kind,
            group_id: sec.group_id,
        });
    }

    let rowspan_constraints = std.ArrayListUnmanaged(RowspanTrackConstraint).empty;
    defer rowspan_constraints.deinit(allocator);

    // Accumulate cell block constraints and single-row baseline ascent/descent.
    let cell_idx: usize = 0;
    while (cell_idx < structure.cells.items.len) : (cell_idx += 1) {
        const placed = structure.cells.items[cell_idx];
        if (placed.source_row >= rows.len) {
            continue;
        }
        const src_row = rows[placed.source_row];
        if (placed.source_cell >= src_row.cells.len) {
            continue;
        }
        const cspec = src_row.cells[placed.source_cell];
        const strut = if (cfg.border_collapse)
            result.collapsed_grid.rangeStrut(placed.visual_row, placed.col, placed.row_span, placed.col_span)
        else
            EdgeSizes.zero();
        const block_insets = cspec.effectiveBlockInsets(strut, cfg.border_collapse);
        const natural_h = cspec.effectiveNaturalHeight(block_insets);
        const css_fixed_h = cspec.outerFixedHeight(block_insets);
        let cell_pct: f32? = null;
        if (ph := cspec.percent_height) {
            cell_pct = tdNormalizePercentRatio(ph);
        }

        const bottom_inset = tdSanitizeNonNegative(cspec.padding.bottom) +
            (if (cfg.border_collapse) tdSanitizeNonNegative(strut.bottom) else cspec.border_bottom.effectiveWidth());
        const top_inset = tdSanitizeNonNegative(cspec.padding.top) +
            (if (cfg.border_collapse) tdSanitizeNonNegative(strut.top) else cspec.border_top.effectiveWidth());

        if (placed.visual_row < row_constraints.items.len) {
            let row_c = *row_constraints.items[placed.visual_row];

            // Track smallest bottom inset as fallback descent for rows with no baseline cells.
            if (fd := row_c.fallback_descent) {
                row_c.fallback_descent = tdMinF32(fd, bottom_inset);
            } else {
                row_c.fallback_descent = bottom_inset;
            }

            // Baseline-aligned non-empty cells contribute to row ascent and descent.
            if (cspec.vertical_align.isBaseline() && !cspec.is_empty) {
                let cell_bl: f32 = 0.0;
                if (bl := cspec.baseline) {
                    cell_bl = tdSanitizeNonNegative(bl) + top_inset;
                } else {
                    cell_bl = tdMaxF32(natural_h - bottom_inset, 0.0);
                }
                if (existing_asc := row_c.ascent) {
                    row_c.ascent = tdMaxF32(existing_asc, cell_bl);
                } else {
                    row_c.ascent = cell_bl;
                }
                if (placed.row_span <= 1) {
                    const cell_desc = tdMaxF32(natural_h - cell_bl, 0.0);
                    row_c.descent = tdMaxF32(row_c.descent, cell_desc);
                }
            }

            let css_fixed_val: f32 = 0.0;
            if (fh := css_fixed_h) {
                css_fixed_val = fh;
            }
            const min_cell_h = tdMaxF32(natural_h, css_fixed_val);
            if (placed.row_span <= 1) {
                row_c.size = tdMaxF32(row_c.size, min_cell_h);
                if (css_fixed_h != null || cell_pct != null) {
                    row_c.constrained = true;
                }
                if (cp := cell_pct) {
                    if (ep := row_c.percent) {
                        row_c.percent = tdMaxF32(ep, cp);
                    } else {
                        row_c.percent = cp;
                    }
                }
            } else {
                row_c.has_rowspan_start = true;
                let end_r = placed.visual_row + placed.row_span;
                if (end_r > num_rows) {
                    end_r = num_rows;
                }
                rowspan_constraints.append(allocator, RowspanTrackConstraint{
                    row_start: placed.visual_row,
                    row_end: end_r,
                    size: min_cell_h,
                    percent: cell_pct,
                })?;
            }
        }
    }

    // ------------------------------------------------------------------------
    // Stage 7: Row Minimums, Rowspan & Table/Section Height Distribution
    // ------------------------------------------------------------------------
    resolveRowMinimums(
        allocator,
        row_constraints.items,
        section_constraints.items,
        rowspan_constraints.items,
        spacing_y,
    )?;

    let nonempty_sections: usize = 0;
    let sec_sum: f32 = 0.0;
    let si_cnt: usize = 0;
    while (si_cnt < section_constraints.items.len) : (si_cnt += 1) {
        sec_sum += section_constraints.items[si_cnt].size;
        if (!section_constraints.items[si_cnt].isEmpty()) {
            nonempty_sections += 1;
        }
    }

    const outer_border_v = outer_border_insets.top + outer_border_insets.bottom;
    const pad_v = cfg.tablePaddingBlock();
    const outer_spacing_v: f32 = if (num_rows > 0) (2.0 * spacing_y) else 0.0;
    const inter_section_v: f32 = if (nonempty_sections > 1)
        (tdFloatFromUsize(nonempty_sections - 1) * spacing_y)
    else
        0.0;
    const block_insets = outer_border_v + pad_v + outer_spacing_v;
    const min_grid_h = sec_sum + inter_section_v + block_insets;
    const explicit_block_target = tdResolveExplicitBlockTarget(cfg, outer_border_v);
    const used_grid_h = tdMaxF32(min_grid_h, explicit_block_target);

    distributeTableHeight(
        allocator,
        row_constraints.items,
        section_constraints.items,
        tdMaxF32(used_grid_h - block_insets, 0.0),
        spacing_y,
    )?;

    // Collect final `row_heights` (honoring `visibility: collapse` rows).
    result.row_heights.ensureTotalCapacity(allocator, num_rows)?;
    let sum_row_h: f32 = 0.0;
    let rh_i: usize = 0;
    while (rh_i < num_rows) : (rh_i += 1) {
        let h = tdSanitizeNonNegative(row_constraints.items[rh_i].size);
        if (structure.rows.items[rh_i].visibility_collapse) {
            h = 0.0;
        }
        result.row_heights.appendAssumeCapacity(h);
        sum_row_h += h;
    }

    const inter_row_spacing_v: f32 = if (num_rows > 1) (tdFloatFromUsize(num_rows - 1) * spacing_y) else 0.0;
    const final_grid_h = tdMaxF32(sum_row_h + inter_row_spacing_v + block_insets, used_grid_h);
    result.grid_height = final_grid_h;

    // ------------------------------------------------------------------------
    // Stage 8: Top & Bottom Captions Layout & Grid Vertical Placement
    // ------------------------------------------------------------------------
    const top_cap_h = tdLayoutCaptionsSide(
        allocator,
        captions,
        .Top,
        result.table_width,
        0.0,
        *result.captions,
    )?;
    result.top_captions_height = top_cap_h;
    result.grid_rect = LayoutRect.new(0.0, top_cap_h, result.grid_width, final_grid_h);

    const bottom_cap_h = tdLayoutCaptionsSide(
        allocator,
        captions,
        .Bottom,
        result.table_width,
        top_cap_h + final_grid_h,
        *result.captions,
    )?;
    result.bottom_captions_height = bottom_cap_h;
    result.table_height = top_cap_h + final_grid_h + bottom_cap_h;

    // Build row grid lines (length `num_rows + 1`) in table-wrapper coordinates.
    result.row_positions.ensureTotalCapacity(allocator, num_rows + 1)?;
    const grid_content_start_y = top_cap_h + (if (cfg.border_collapse)
        outer_border_insets.top
    else
        (outer_border_insets.top + tdSanitizeNonNegative(cfg.padding.top) + spacing_y));

    let cursor_y = grid_content_start_y;
    result.row_positions.appendAssumeCapacity(cursor_y);
    let r_pos_i: usize = 0;
    while (r_pos_i < num_rows) : (r_pos_i += 1) {
        cursor_y += result.row_heights.items[r_pos_i];
        if (r_pos_i + 1 < num_rows) {
            cursor_y += spacing_y;
        }
        result.row_positions.appendAssumeCapacity(cursor_y);
    }

    // ------------------------------------------------------------------------
    // Stage 9: Shared Row Baselines & Cell Vertical Alignment Offsets
    // ------------------------------------------------------------------------
    result.row_baselines.ensureTotalCapacity(allocator, num_rows)?;
    let rb_i: usize = 0;
    while (rb_i < num_rows) : (rb_i += 1) {
        const rc = row_constraints.items[rb_i];
        let bl: f32 = 0.0;
        if (asc := rc.ascent) {
            bl = asc;
        } else if (fd := rc.fallback_descent) {
            bl = tdMaxF32(result.row_heights.items[rb_i] - fd, 0.0);
        } else {
            bl = result.row_heights.items[rb_i];
        }
        result.row_baselines.appendAssumeCapacity(bl);
    }

    if (num_rows > 0) {
        result.first_baseline = result.row_positions.items[0] + result.row_baselines.items[0];
        result.last_baseline = result.row_positions.items[num_rows - 1] + result.row_baselines.items[num_rows - 1];
    }

    const tracks_x_start = if (num_cols > 0)
        tdMinF32(result.col_positions.items[0], result.col_positions.items[num_cols])
    else
        grid_content_start_x;
    const tracks_x_width = if (num_cols > 0)
        @abs(result.col_positions.items[num_cols] - result.col_positions.items[0])
    else
        0.0;
    const tracks_y_start = if (num_rows > 0) result.row_positions.items[0] else grid_content_start_y;
    const tracks_y_height = if (num_rows > 0)
        tdMaxF32(result.row_positions.items[num_rows] - result.row_positions.items[0], 0.0)
    else
        0.0;
    const rel_cb_w = tracks_x_width;
    const rel_cb_h = tracks_y_height;
    const rel_cb_h_definite = (cfg.explicit_height != null);

    // Materialize every cell's resolved geometry, content_y_offset, and 4 borders.
    result.cells.ensureTotalCapacity(allocator, structure.cells.items.len)?;
    let ci_out: usize = 0;
    while (ci_out < structure.cells.items.len) : (ci_out += 1) {
        const placed = structure.cells.items[ci_out];
        if (placed.source_row >= rows.len) {
            continue;
        }
        const src_row = rows[placed.source_row];
        if (placed.source_cell >= src_row.cells.len) {
            continue;
        }
        const cspec = src_row.cells[placed.source_cell];

        // Compute cell horizontal bounds from `col_positions` (handles RTL cleanly).
        const col_end = tdMinUsize(placed.col + placed.col_span, num_cols);
        const row_end = tdMinUsize(placed.visual_row + placed.row_span, num_rows);

        const x_a = result.col_positions.items[placed.col];
        const x_b = result.col_positions.items[col_end];
        const cell_x = tdMinF32(x_a, x_b);
        let cell_w = @abs(x_b - x_a);
        if (!cfg.border_collapse && col_end < num_cols && cell_w >= spacing_x) {
            cell_w -= spacing_x;
        }
        if (cfg.rtl && !cfg.border_collapse && col_end < num_cols) {
            // Adjust left edge in RTL when inter-column spacing was included.
            const adjusted_x = tdMinF32(x_a, x_b) + spacing_x;
            const adjusted_w = tdMaxF32(@abs(x_b - x_a) - spacing_x, 0.0);
            * = adjusted_x;
            cell_w = adjusted_w;
        }

        const y_a = result.row_positions.items[placed.visual_row];
        const y_b = result.row_positions.items[row_end];
        let cell_h = tdMaxF32(y_b - y_a, 0.0);
        if (!cfg.border_collapse && row_end < num_rows && cell_h >= spacing_y) {
            cell_h -= spacing_y;
        }

        // Resolve final borders and half-width strut.
        let resolved_borders = CellResolvedBorders{
            top: cspec.border_top,
            right: cspec.border_right,
            bottom: cspec.border_bottom,
            left: cspec.border_left,
        };
        let border_strut = EdgeSizes{
            top: cspec.border_top.effectiveWidth(),
            right: cspec.border_right.effectiveWidth(),
            bottom: cspec.border_bottom.effectiveWidth(),
            left: cspec.border_left.effectiveWidth(),
        };
        if (cfg.border_collapse) {
            resolved_borders = result.collapsed_grid.resolveCellBorders(
                placed.visual_row,
                placed.col,
                placed.row_span,
                placed.col_span,
            );
            border_strut = result.collapsed_grid.rangeStrut(
                placed.visual_row,
                placed.col,
                placed.row_span,
                placed.col_span,
            );
        }

        const top_inset = tdSanitizeNonNegative(cspec.padding.top) + tdSanitizeNonNegative(border_strut.top);
        const right_inset = tdSanitizeNonNegative(cspec.padding.right) + tdSanitizeNonNegative(border_strut.right);
        const bottom_inset = tdSanitizeNonNegative(cspec.padding.bottom) + tdSanitizeNonNegative(border_strut.bottom);
        const left_inset = tdSanitizeNonNegative(cspec.padding.left) + tdSanitizeNonNegative(border_strut.left);
        const cell_block_insets = top_inset + bottom_inset;
        const natural_content_h = tdMaxF32(tdSanitizeNonNegative(cspec.natural_height) - cell_block_insets, 0.0);

        let cell_bl_outer: f32? = null;
        if (bl := cspec.baseline) {
            cell_bl_outer = tdSanitizeNonNegative(bl) + top_inset;
        } else if (cspec.vertical_align.isBaseline() && !cspec.is_empty) {
            cell_bl_outer = tdMaxF32(tdSanitizeNonNegative(cspec.natural_height) - bottom_inset, 0.0);
        }

        const row_bl = if (placed.visual_row < result.row_baselines.items.len)
            result.row_baselines.items[placed.visual_row]
        else
            0.0;

        const valign = computeCellVerticalAlignment(
            cspec.vertical_align,
            cell_h,
            top_inset,
            bottom_inset,
            natural_content_h,
            cell_bl_outer,
            row_bl,
        );

        const sec_rel = if (placed.section_idx < structure.sections.items.len)
            structure.sections.items[placed.section_idx].relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl)
        else
            TableRelativeOffset{};
        const row_rel = if (placed.visual_row < structure.rows.items.len)
            structure.rows.items[placed.visual_row].relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl)
        else
            TableRelativeOffset{};
        const cell_rel = cspec.relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl);
        const total_cell_dx = sec_rel.x + row_rel.x + cell_rel.x;
        const total_cell_dy = sec_rel.y + row_rel.y + cell_rel.y;

        const is_hidden_empty = !cfg.border_collapse && cspec.is_empty && (cspec.empty_cells_hide || cfg.empty_cells_hide);
        const cell_rect = LayoutRect{
            x: cell_x + total_cell_dx,
            y: y_a + total_cell_dy,
            width: cell_w,
            height: cell_h,
            visible: !is_hidden_empty && !structure.rows.items[placed.visual_row].visibility_collapse,
        };
        const content_w = tdMaxF32(cell_w - left_inset - right_inset, 0.0);
        const content_h = tdMaxF32(cell_h - top_inset - bottom_inset - valign.content_y_offset, 0.0);
        const content_rect = LayoutRect{
            x: cell_x + left_inset + total_cell_dx,
            y: y_a + top_inset + valign.content_y_offset + total_cell_dy,
            width: content_w,
            height: content_h,
            visible: cell_rect.visible,
        };

        result.cells.appendAssumeCapacity(DeepTableCellLayout{
            box_id: placed.box_id,
            dom_node: placed.dom_node,
            visual_row: @intCast(placed.visual_row),
            source_row: @intCast(placed.source_row),
            col: @intCast(placed.col),
            colspan: @intCast(placed.col_span),
            rowspan: @intCast(placed.row_span),
            row_group_idx: placed.row_group_idx,
            rect: cell_rect,
            content_rect: content_rect,
            content_y_offset: valign.content_y_offset,
            baseline: valign.effective_baseline,
            row_baseline: row_bl,
            vertical_align: cspec.vertical_align,
            is_hidden_empty: is_hidden_empty,
            resolved_top: resolved_borders.top,
            resolved_right: resolved_borders.right,
            resolved_bottom: resolved_borders.bottom,
            resolved_left: resolved_borders.left,
            border_strut: border_strut,
            relative_offset_x: total_cell_dx,
            relative_offset_y: total_cell_dy,
        });
    }

    // ------------------------------------------------------------------------
    // Stage 10: Structural Geometry Projection & Collapsed Border Segments
    // ------------------------------------------------------------------------
    // Project visual rows (inheriting section relative offset + row relative offset).
    result.rows.ensureTotalCapacity(allocator, num_rows)?;
    let r_out: usize = 0;
    while (r_out < num_rows) : (r_out += 1) {
        const vrow = structure.rows.items[r_out];
        const y0 = result.row_positions.items[r_out];
        const h = result.row_heights.items[r_out];
        const has_bl = row_constraints.items[r_out].ascent != null;
        const sec_rel = if (vrow.section_idx < structure.sections.items.len)
            structure.sections.items[vrow.section_idx].relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl)
        else
            TableRelativeOffset{};
        const row_rel = vrow.relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl);
        const total_row_dx = sec_rel.x + row_rel.x;
        const total_row_dy = sec_rel.y + row_rel.y;
        result.rows.appendAssumeCapacity(DeepTableRowLayout{
            box_id: vrow.box_id,
            dom_node: vrow.dom_node,
            visual_row: @intCast(vrow.visual_row),
            source_row: @intCast(vrow.source_row),
            group_kind: vrow.group_kind,
            group_id: vrow.group_id,
            rect: LayoutRect{
                x: tracks_x_start + total_row_dx,
                y: y0 + total_row_dy,
                width: tracks_x_width,
                height: h,
                visible: !vrow.visibility_collapse,
            },
            baseline: result.row_baselines.items[r_out],
            has_baseline: has_bl,
            relative_offset_x: total_row_dx,
            relative_offset_y: total_row_dy,
        });
    }

    // Project visual sections (`<thead>`, `<tbody>`, `<tfoot>`) with section relative offset.
    result.sections.ensureTotalCapacity(allocator, structure.sections.items.len)?;
    let s_out: usize = 0;
    while (s_out < structure.sections.items.len) : (s_out += 1) {
        const sec = structure.sections.items[s_out];
        let sec_y = grid_content_start_y;
        let sec_h: f32 = 0.0;
        if (sec.row_start < sec.row_end && sec.row_end <= num_rows) {
            sec_y = result.row_positions.items[sec.row_start];
            const sec_y_end = result.row_positions.items[sec.row_end];
            sec_h = tdMaxF32(sec_y_end - sec_y, 0.0);
            if (!cfg.border_collapse && sec.row_end < num_rows && sec_h >= spacing_y) {
                sec_h -= spacing_y;
            }
        }
        const sec_rel = sec.relative.resolveOffset(rel_cb_w, rel_cb_h, rel_cb_h_definite, cfg.rtl);
        result.sections.appendAssumeCapacity(DeepTableSectionLayout{
            group_id: sec.group_id,
            kind: sec.kind,
            row_start: @intCast(sec.row_start),
            row_end: @intCast(sec.row_end),
            rect: LayoutRect.new(tracks_x_start + sec_rel.x, sec_y + sec_rel.y, tracks_x_width, sec_h),
            relative_offset_x: sec_rel.x,
            relative_offset_y: sec_rel.y,
        });
    }

    // Project `<col>` / `<colgroup>` boxes.

    result.columns.ensureTotalCapacity(allocator, structure.columns.items.len)?;
    let col_out: usize = 0;
    while (col_out < structure.columns.items.len) : (col_out += 1) {
        const cbox = structure.columns.items[col_out];
        const c_start = tdMinUsize(cbox.start_col, num_cols);
        const c_end = tdMinUsize(cbox.endCol(), num_cols);
        const xa = result.col_positions.items[c_start];
        const xb = result.col_positions.items[c_end];
        let cw = @abs(xb - xa);
        if (!cfg.border_collapse && c_end < num_cols && cw >= spacing_x) {
            cw -= spacing_x;
        }
        result.columns.appendAssumeCapacity(DeepTableColumnLayout{
            box_id: cbox.box_id,
            col_group_id: cbox.col_group_id,
            start_col: @intCast(cbox.start_col),
            span: @intCast(cbox.span),
            rect: LayoutRect.new(tdMinF32(xa, xb), tracks_y_start, cw, tracks_y_height),
        });
    }

    // Generate paint-ready joint-adjusted collapsed border segments.
    if (cfg.border_collapse && num_rows > 0 && num_cols > 0) {
        result.collapsed_grid.setGeometry(result.col_positions.items, result.row_positions.items)?;
    }

    return result;
}

fn tdMinUsize(a: usize, b: usize): usize {
    return if (a < b) a else b;
}
