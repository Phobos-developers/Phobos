#pragma once

#include <array>
#include <windows.h>
#include <windowsx.h>
#include <GadgetClass.h>
#include <cstdint>
#include <string>
#include <vector>

struct CommandButtonData;
class SkillButton;
struct SkillPanel;

namespace OriginalSidebar
{
	struct Slot
	{
		uint64_t SkillId = 0;
		uint64_t PanelId = 0;
		CommandButtonData* Data = nullptr;
		SkillButton* Button = nullptr;
		int TabIndex = 0;
		mutable uint64_t LastInfoHash = 0;
		mutable bool HasLastInfoHash = false;
	};

	struct TabState
	{
		bool Active = false;
		RectangleStruct Rect{};
		int TopRow = 0;
		std::vector<Slot> Slots{};
	};

	void Reset();
	void Invalidate();
	void MarkDirty();
	void Rebuild();
	const std::array<TabState, 4>& GetTabs();
	bool TabOverrideActive(int tab);
	bool HandleClick();
	bool HandleClickAt(const Point2D& point, GadgetFlag flags);
	bool UpdateHover();
	void RefreshLayout();
	bool HitTest(const Point2D& point);
	bool IsCursorOverSidebar();
	void ScrollActiveTab(int delta);
	bool HandleMouseWheel(WPARAM wParam);
	bool ShouldSkipNativeWheelScroll();
	void SyncSkillTooltip();
	void QueueClick(const Point2D& point, GadgetFlag flags);
	void ProcessPendingClick();
	void LayoutPanels();
	Slot* SlotAt(int tabIndex, int visibleSlot);
}
