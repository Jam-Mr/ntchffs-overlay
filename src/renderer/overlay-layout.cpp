#ifdef _WIN32

#include "overlay-layout.h"
#include <algorithm>

// --- Layout constants (at 100% scale) ---
const int BASE_WIDTH_HORIZONTAL = 776;
const int BASE_HEIGHT_HORIZONTAL = 132;
const int BASE_WIDTH_VERTICAL = 320;
const int BASE_HEIGHT_VERTICAL = 408;

const int PANEL_WIDTH = 140;
const int PANEL_HEIGHT = 110;
const int BUTTON_HEIGHT = 50;
const int BUTTON_SPACING = 10;

const int MAIN_MARGIN_H = 20;
const int MAIN_MARGIN_V = 15;
const int PANEL_SPACING = 15;

const int SETTINGS_GAP = 10;
const int SETTINGS_MARGIN = 10;
const int SETTINGS_BUTTON_SIZE = 26;
const int SETTINGS_CONTAINER_PADDING_H = 6;
const int SETTINGS_CONTAINER_PADDING_V = 4;
const int SETTINGS_BUTTON_SPACING = 4;

const int STATS_SPACING = 8;
const int STATS_HEIGHT = 84;
const int STATS_MARGIN = 10;
const int STATS_WIDTH_HORIZONTAL = 200;
const int STATS_WIDTH_VERTICAL = 160;

namespace {

int ScalePx(int value, int scalePercent)
{
	if (scalePercent == 100)
		return value;
	return (value * scalePercent + 50) / 100;
}

} // namespace

OverlayLayoutManager::OverlayLayoutManager() {
}

RECT OverlayLayoutManager::GetScreenWorkArea() const {
	RECT workArea = {0};
	SystemParametersInfo(SPI_GETWORKAREA, 0, &workArea, 0);
	return workArea;
}

RECT OverlayLayoutManager::GetMonitorBoundsForPoint(POINT screenPoint) const
{
	RECT monitorBounds = GetScreenWorkArea();
	HMONITOR monitor = MonitorFromPoint(screenPoint, MONITOR_DEFAULTTONEAREST);
	if (monitor) {
		MONITORINFO monitorInfo = {};
		monitorInfo.cbSize = sizeof(MONITORINFO);
		if (GetMonitorInfo(monitor, &monitorInfo)) {
			monitorBounds = monitorInfo.rcMonitor;
		}
	}
	return monitorBounds;
}

namespace {

struct MonitorEnumContext {
	int targetIndex;
	int currentIndex;
	RECT workArea;
	RECT monitorBounds;
	bool found;
	int count;
};

BOOL CALLBACK OverlayMonitorEnumProc(HMONITOR monitor, HDC, LPRECT, LPARAM lParam)
{
	auto *ctx = reinterpret_cast<MonitorEnumContext *>(lParam);
	if (!ctx)
		return FALSE;

	if (ctx->targetIndex < 0) {
		ctx->count++;
		return TRUE;
	}

	if (ctx->currentIndex == ctx->targetIndex) {
		MONITORINFO info = {};
		info.cbSize = sizeof(MONITORINFO);
		if (GetMonitorInfo(monitor, &info)) {
			ctx->workArea = info.rcWork;
			ctx->monitorBounds = info.rcMonitor;
			ctx->found = true;
		}
		return FALSE;
	}

	ctx->currentIndex++;
	return TRUE;
}

} // namespace

int OverlayLayoutManager::GetMonitorCount() const
{
	MonitorEnumContext ctx = {};
	ctx.targetIndex = -1;
	EnumDisplayMonitors(nullptr, nullptr, OverlayMonitorEnumProc, reinterpret_cast<LPARAM>(&ctx));
	return ctx.count > 0 ? ctx.count : 1;
}

bool OverlayLayoutManager::GetMonitorInfoByIndex(int index, RECT &workArea, RECT &monitorBounds) const
{
	const int count = GetMonitorCount();
	if (count <= 0)
		return false;
	if (index < 0)
		index = 0;
	if (index >= count)
		index = count - 1;

	MonitorEnumContext ctx = {};
	ctx.targetIndex = index;
	EnumDisplayMonitors(nullptr, nullptr, OverlayMonitorEnumProc, reinterpret_cast<LPARAM>(&ctx));
	if (!ctx.found)
		return false;

	workArea = ctx.workArea;
	monitorBounds = ctx.monitorBounds;
	return true;
}

RECT OverlayLayoutManager::GetMonitorWorkAreaByIndex(int index) const
{
	RECT workArea = GetScreenWorkArea();
	RECT monitorBounds = {};
	if (GetMonitorInfoByIndex(index, workArea, monitorBounds))
		return workArea;
	return GetScreenWorkArea();
}

RECT OverlayLayoutManager::GetMonitorWorkAreaAtCursor() const
{
	POINT cursor = {};
	if (!GetCursorPos(&cursor))
		return GetScreenWorkArea();

	HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
	if (!monitor)
		return GetScreenWorkArea();

	MONITORINFO info = {};
	info.cbSize = sizeof(MONITORINFO);
	if (!GetMonitorInfo(monitor, &info))
		return GetScreenWorkArea();
	return info.rcWork;
}

RECT OverlayLayoutManager::ResolveWorkArea(OverlayMonitorMode mode, int specificIndex) const
{
	switch (mode) {
	case OverlayMonitorMode::Specific:
		return GetMonitorWorkAreaByIndex(specificIndex);
	case OverlayMonitorMode::Cursor:
		return GetMonitorWorkAreaAtCursor();
	case OverlayMonitorMode::Primary:
	default:
		return GetScreenWorkArea();
	}
}

void OverlayLayoutManager::CalculateBaseSize(OverlayOrientation orientation, int &width, int &height) {
	if (orientation == OverlayOrientation::Horizontal) {
		width = BASE_WIDTH_HORIZONTAL;
		height = BASE_HEIGHT_HORIZONTAL;
	} else {
		width = BASE_WIDTH_VERTICAL;
		height = BASE_HEIGHT_VERTICAL;
	}
}

void OverlayLayoutManager::CalculateSettingsSize(int &width, int &height) {
	int buttonCount = 2;
	width = buttonCount * SETTINGS_BUTTON_SIZE +
	        (buttonCount - 1) * SETTINGS_BUTTON_SPACING +
	        SETTINGS_CONTAINER_PADDING_H * 2;
	height = SETTINGS_BUTTON_SIZE + SETTINGS_CONTAINER_PADDING_V * 2;
}

void OverlayLayoutManager::CalculateWindowOffset(OverlayPosition position, bool statsVisible,
                                                 const OverlayLayout &layout, int &offsetX, int &offsetY) {
	(void)layout;
	offsetX = 0;
	const bool statsAbove = (position == OverlayPosition::Bottom ||
	                         position == OverlayPosition::BottomLeft ||
	                         position == OverlayPosition::BottomRight);
	offsetY = statsAbove && statsVisible ? STATS_MARGIN + STATS_HEIGHT + STATS_SPACING : 0;
}

void OverlayLayoutManager::CalculateWindowSize(OverlayPosition position, OverlayOrientation orientation,
                                               bool statsVisible, const OverlayLayout &layout,
                                               int &width, int &height) {
	(void)position;
	(void)layout;
	CalculateBaseSize(orientation, width, height);
	if (statsVisible)
		height += STATS_SPACING + STATS_HEIGHT + STATS_MARGIN;
}

void OverlayLayoutManager::CalculateMainOverlayRect(const OverlayLayout &layout, RECT &rect) {
	rect.left = layout.offsetX;
	rect.top = layout.offsetY;
	rect.right = rect.left + layout.baseWidth;
	rect.bottom = rect.top + layout.baseHeight;
}

void OverlayLayoutManager::CalculateSettingsRect(OverlayPosition position, const OverlayLayout &layout, RECT &rect) {
	(void)position;
	// Both toolbar buttons are inside the main shell in either orientation.
	const int x = layout.offsetX;
	const int y = layout.offsetY;
	if (layout.baseWidth == BASE_WIDTH_HORIZONTAL)
		rect = {x + 570, y + 12, x + 764, y + 120};
	else
		rect = {x + 12, y + 336, x + 308, y + 396};
}

void OverlayLayoutManager::CalculateStatsRect(OverlayPosition position, OverlayOrientation orientation,
                                            bool statsVisible, const OverlayLayout &layout, RECT &rect) {
	if (!statsVisible) {
		rect = {0};
		return;
	}

	int statsWidth = (orientation == OverlayOrientation::Horizontal) ?
	                 STATS_WIDTH_HORIZONTAL : STATS_WIDTH_VERTICAL;
	int statsHeight = STATS_HEIGHT;

	bool placeAbove = (position == OverlayPosition::Bottom ||
	                  position == OverlayPosition::BottomLeft ||
	                  position == OverlayPosition::BottomRight);

	int margin = 10;
	rect.left = layout.offsetX + layout.baseWidth - statsWidth - margin;

	if (placeAbove) {
		rect.top = STATS_MARGIN;
	} else {
		rect.top = layout.offsetY + layout.baseHeight + STATS_SPACING;
	}

	rect.right = rect.left + statsWidth;
	rect.bottom = rect.top + statsHeight;
}

void OverlayLayoutManager::CalculatePanelRects(OverlayOrientation orientation, const OverlayLayout &layout) {
	auto &mutableLayout = const_cast<OverlayLayout &>(layout);
	const LONG x = layout.offsetX;
	const LONG y = layout.offsetY;
	const auto makeRect = [x, y](LONG left, LONG top, LONG right, LONG bottom) {
		return RECT{x + left, y + top, x + right, y + bottom};
	};
	// Replay keeps its original two-part target and room for the preset picker.
	// All six actions use the same existing hit-test and event handlers.
	if (orientation == OverlayOrientation::Horizontal) {
		mutableLayout.recordingPanelRect = makeRect(12, 12, 194, 120);
		mutableLayout.replayPanelRect = makeRect(204, 12, 386, 120);
		mutableLayout.recordFolderButtonRect = makeRect(402, 12, 478, 120);
		mutableLayout.showOBSButtonRect = makeRect(488, 12, 564, 120);
		mutableLayout.statsButtonRect = makeRect(580, 12, 667, 120);
		mutableLayout.settingsButtonRect = makeRect(677, 12, 764, 120);
		mutableLayout.buttonsContainerRect = makeRect(402, 12, 564, 120);
	} else {
		mutableLayout.recordingPanelRect = makeRect(12, 12, 308, 76);
		mutableLayout.replayPanelRect = makeRect(12, 86, 308, 196);
		mutableLayout.recordFolderButtonRect = makeRect(12, 210, 308, 264);
		mutableLayout.showOBSButtonRect = makeRect(12, 274, 308, 328);
		mutableLayout.statsButtonRect = makeRect(12, 340, 155, 396);
		mutableLayout.settingsButtonRect = makeRect(165, 340, 308, 396);
		mutableLayout.buttonsContainerRect = makeRect(12, 210, 308, 328);
	}
}

void OverlayLayoutManager::CalculateLayout(OverlayPosition position, int margin,
                                          OverlayOrientation orientation,
                                          bool statsVisible,
                                          int scalePercent,
                                          OverlayLayout &layout) {
	memset(&layout, 0, sizeof(layout));

	if (scalePercent < 50)
		scalePercent = 50;
	if (scalePercent > 300)
		scalePercent = 300;

	CalculateBaseSize(orientation, layout.baseWidth, layout.baseHeight);

	int settingsWidth, settingsHeight;
	CalculateSettingsSize(settingsWidth, settingsHeight);

	CalculateWindowSize(position, orientation, statsVisible, layout,
	                   layout.windowWidth, layout.windowHeight);

	CalculateWindowOffset(position, statsVisible, layout, layout.offsetX, layout.offsetY);

	CalculateMainOverlayRect(layout, layout.mainOverlayRect);

	layout.settingsOnLeft = (position == OverlayPosition::Right ||
	                        position == OverlayPosition::TopRight ||
	                        position == OverlayPosition::BottomRight);

	layout.statsAbove = (position == OverlayPosition::Bottom ||
	                    position == OverlayPosition::BottomLeft ||
	                    position == OverlayPosition::BottomRight);

	CalculateSettingsRect(position, layout, layout.settingsRect);
	CalculateStatsRect(position, orientation, statsVisible, layout, layout.statsRect);

	CalculatePanelRects(orientation, layout);

	if (scalePercent == 100)
		return;

	auto scaleRect = [&](RECT &r) {
		if (r.right <= r.left && r.bottom <= r.top)
			return;
		r.left = ScalePx(r.left, scalePercent);
		r.top = ScalePx(r.top, scalePercent);
		r.right = ScalePx(r.right, scalePercent);
		r.bottom = ScalePx(r.bottom, scalePercent);
	};

	layout.baseWidth = ScalePx(layout.baseWidth, scalePercent);
	layout.baseHeight = ScalePx(layout.baseHeight, scalePercent);
	layout.windowWidth = ScalePx(layout.windowWidth, scalePercent);
	layout.windowHeight = ScalePx(layout.windowHeight, scalePercent);
	layout.offsetX = ScalePx(layout.offsetX, scalePercent);
	layout.offsetY = ScalePx(layout.offsetY, scalePercent);

	scaleRect(layout.mainOverlayRect);
	scaleRect(layout.settingsRect);
	scaleRect(layout.statsRect);
	scaleRect(layout.recordingPanelRect);
	scaleRect(layout.replayPanelRect);
	scaleRect(layout.buttonsContainerRect);
	scaleRect(layout.recordFolderButtonRect);
	scaleRect(layout.showOBSButtonRect);
	scaleRect(layout.settingsButtonRect);
	scaleRect(layout.statsButtonRect);
}

POINT OverlayLayoutManager::CalculateWindowPosition(OverlayPosition position, int margin,
                                                    const OverlayLayout &layout) {
	return CalculateWindowPosition(position, margin, layout, GetScreenWorkArea());
}

POINT OverlayLayoutManager::CalculateWindowPosition(OverlayPosition position, int margin,
                                                    const OverlayLayout &layout, const RECT &workArea) {
	POINT windowPos = {0, 0};

	int mainOverlayX = 0, mainOverlayY = 0;
	const int workWidth = workArea.right - workArea.left;
	const int workHeight = workArea.bottom - workArea.top;

	switch (position) {
	case OverlayPosition::Top:
		mainOverlayX = (workWidth - layout.baseWidth) / 2;
		mainOverlayY = margin;
		break;
	case OverlayPosition::Bottom:
		mainOverlayX = (workWidth - layout.baseWidth) / 2;
		mainOverlayY = workHeight - layout.baseHeight - margin;
		break;
	case OverlayPosition::Left:
		mainOverlayX = margin;
		mainOverlayY = (workHeight - layout.baseHeight) / 2;
		break;
	case OverlayPosition::Right:
		mainOverlayX = workWidth - layout.baseWidth - margin;
		mainOverlayY = (workHeight - layout.baseHeight) / 2;
		break;
	case OverlayPosition::TopLeft:
		mainOverlayX = margin;
		mainOverlayY = margin;
		break;
	case OverlayPosition::TopRight:
		mainOverlayX = workWidth - layout.baseWidth - margin;
		mainOverlayY = margin;
		break;
	case OverlayPosition::BottomLeft:
		mainOverlayX = margin;
		mainOverlayY = workHeight - layout.baseHeight - margin;
		break;
	case OverlayPosition::BottomRight:
		mainOverlayX = workWidth - layout.baseWidth - margin;
		mainOverlayY = workHeight - layout.baseHeight - margin;
		break;
	case OverlayPosition::Center:
		mainOverlayX = (workWidth - layout.baseWidth) / 2;
		mainOverlayY = (workHeight - layout.baseHeight) / 2;
		break;
	}

	// Window origin is main-overlay position minus the adaptive container offset.
	windowPos.x = workArea.left + mainOverlayX - layout.offsetX;
	windowPos.y = workArea.top + mainOverlayY - layout.offsetY;

	return windowPos;
}

#endif // _WIN32
