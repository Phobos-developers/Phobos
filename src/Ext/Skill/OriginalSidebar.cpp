#include "OriginalSidebar.h"

#include <algorithm>
#include <Helpers/Macro.h>
#include <SidebarClass.h>
#include <ScenarioClass.h>
#include <Surface.h>
#include <WWMouseClass.h>
#include <ToolTipManager.h>
#include <CCToolTip.h>
#include <Utilities/Macro.h>

#include <Ext/Skill/CommandUI.h>
#include <Ext/Skill/SkillAdapter.h>
#include <Ext/Skill/SkillUI.h>
#include <Unsorted.h>
#include <Utilities/Debug.h>

namespace OriginalSidebar
{

	namespace
	{
		std::array<TabState, 4> Tabs{};
		bool SidebarDirty = true;
		int LastAnimatedCheckLogicFrame = -1;
		uint64_t LastSyncedTooltipButtonId = 0;
		Point2D LastSyncedTooltipMousePos{ -1, -1 };
		int LastSyncedTooltipLogicFrame = -1;
		std::wstring LastSyncedTooltipText{};
		bool TooltipOwnedOnSidebar = false;

		struct CameoGeometry
		{
			int OriginX = 0;
			int OriginY = 0;
			int ColumnPitch = 64;
			int RowPitch = 50;
			int Rows = 1;
		};

		CameoGeometry QueryCameoGeometry()
		{
			const RectangleStruct sidebar = DSurface::SidebarBounds;
			const int side = ScenarioClass::Instance
				? ScenarioClass::Instance->PlayerSideIndex : 1;

			const int engineOriginX = Make_Global<int>(0xB0B4F4);
			const int engineOriginY = Make_Global<int>(0xB0B4F8);
			const int engineColPitch = Make_Global<int>(0xB0B4FC);
			const int engineRowPitch = Make_Global<int>(0xB0B500);
			const int engineAreaHeight = Make_Global<int>(0xB0B504);

			CameoGeometry geom{};
			geom.OriginX = engineOriginX > 0 ? engineOriginX : (sidebar.X + 22);
			geom.OriginY = engineOriginY > 0 ? engineOriginY : (sidebar.Y + 69);
			geom.ColumnPitch = engineColPitch > 0 ? engineColPitch : (side == 0 ? 63 : 64);
			geom.RowPitch = engineRowPitch > 0 ? engineRowPitch : 50;

			if (engineAreaHeight > 0 && geom.RowPitch > 0)
			{
				geom.Rows = std::clamp(engineAreaHeight / geom.RowPitch, 1, 30);
			}
			else
			{
				const int reserved = (side == 0) ? 0x1A : 0x12;
				const int available = sidebar.Y - geom.OriginY - reserved + sidebar.Height - 7;
				geom.Rows = std::clamp(available / geom.RowPitch, 1, 30);
			}
			return geom;
		}

		const CommandSetData* DynamicSetOf(const SkillPanel& panel)
		{
			return panel.Set && (panel.Set->Collector || panel.Set->ShowPassengers)
				? panel.Set : nullptr;
		}

		int ResolveTab(const SkillPanel& panel, const CommandButtonData* button)
		{
			if (button && button->OverrideGoTo >= 0 && button->OverrideGoTo < 4)
			{
				return button->OverrideGoTo;
			}
			const CommandSetData* dynamicSet = DynamicSetOf(panel);
			if (dynamicSet && dynamicSet->OriginalTab >= 0 && dynamicSet->OriginalTab < 4)
			{
				return dynamicSet->OriginalTab;
			}
			const SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
			if (group && group->OriginalTab >= 0 && group->OriginalTab < 4)
			{
				return group->OriginalTab;
			}
			return 0;
		}

		int VisibleRows()
		{
			return QueryCameoGeometry().Rows;
		}

		void RequestNativeSidebarBackgroundRedraw()
		{
			SidebarDirty = true;
			if (SidebarClass* sidebar = &SidebarClass::Instance)
			{
				sidebar->SidebarBackgroundNeedsRedraw = true;
				sidebar->SidebarNeedsRedraw = true;
			}
		}
	}

	int LastRenderedActiveTab = -1;

	void MarkDirty()
	{
		SidebarDirty = true;
		LastAnimatedCheckLogicFrame = -1;
	}

	bool TabOverrideActive(int tab)
	{
		return tab >= 0 && tab < 4 && Tabs[tab].Active;
	}

	void ClearSidebarPanelLayout(const SkillPanel& panel)
	{
		if (panel.Bar)
		{
			panel.Bar->SidebarSurface = false;
			panel.Bar->SetUiHidden(true);
			SkillUIManager::SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, false);
		}
		for (SkillButton* button : panel.Buttons)
		{
			if (button)
			{
				button->SidebarSurface = false;
				button->LayoutVisible = false;
				SkillUIManager::SetGadgetInGScreen(button, button->InGScreen, false);
			}
		}
	}

	void SetSidebarBarVisible(const SkillPanel& panel, bool visible)
	{
		if (panel.Bar)
		{
			panel.Bar->SidebarSurface = visible;
			panel.Bar->SetUiHidden(!visible);
			SkillUIManager::SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, false);
		}
	}

	void ClearPanelSidebarFlags()
	{
		for (const SkillPanel& panel : SkillUIManager::Instance.GetPanels())
		{
			if (panel.Presentation == SkillPanelPresentation::Sidebar)
			{
				ClearSidebarPanelLayout(panel);
			}
		}
	}

	Slot* SlotAt(int tabIndex, int visibleSlot)
	{
		if (tabIndex < 0 || tabIndex >= 4 || visibleSlot < 0)
		{
			return nullptr;
		}
		auto& slots = Tabs[tabIndex].Slots;
		return visibleSlot < static_cast<int>(slots.size()) ? &slots[visibleSlot] : nullptr;
	}


	void RefreshLayout()
	{
		LayoutPanels();
	}

	void LayoutPanels()
	{
		if (false)
		{
			return;
		}

		const int activeTab = SidebarClass::Instance.ActiveTabIndex;
		if (activeTab < 0 || activeTab >= 4)
		{
			return;
		}

		ClearPanelSidebarFlags();

		const auto& slots = Tabs[activeTab].Slots;
		if (slots.empty())
		{
			return;
		}

		const CameoGeometry geom = QueryCameoGeometry();
		Tabs[activeTab].Rect = {
			geom.OriginX,
			geom.OriginY,
			geom.ColumnPitch + 60,
			geom.Rows * geom.RowPitch };
		const RectangleStruct& tabRect = Tabs[activeTab].Rect;

		for (int i = 0; i < static_cast<int>(slots.size()); ++i)
		{
			const Slot& slot = slots[i];
			SkillButton* button = slot.Button;
			if (!button || !button->Button)
			{
				continue;
			}
			SkillPanel* panel = SkillUIManager::Instance.FindPanelById(slot.PanelId);
			if (panel && panel->Bar && !panel->Bar->SidebarSurface)
			{
				SetSidebarBarVisible(*panel, true);
				panel->Bar->X = tabRect.X;
				panel->Bar->Y = tabRect.Y;
				panel->Bar->Width = tabRect.Width;
				panel->Bar->Height = tabRect.Height;
			}

			const int row = i / 2 - Tabs[activeTab].TopRow;
			if (row < 0 || row >= geom.Rows)
			{
				continue;
			}
			const int column = i % 2;
			button->SidebarSurface = true;
			button->X = geom.OriginX + column * geom.ColumnPitch;
			button->Y = geom.OriginY + row * geom.RowPitch + 1;
			button->LayoutVisible = true;
			if (!button->InGScreen)
			{
				SkillUIManager::SetGadgetInGScreen(button, button->InGScreen, true);
			}
		}
		SidebarDirty = true;
	}

	namespace
	{
		Point2D PendingPoint{};
		GadgetFlag PendingFlags = GadgetFlag::LeftPress;
		int PendingTab = -1;
		bool HasPendingClick = false;
	}

	bool IsCursorOverSidebar()
	{
		if (!SkillUIManager::IsGameplayMouseAllowed()
			|| false
			|| !SidebarClass::Instance.IsSidebarActive
			|| !TabOverrideActive(SidebarClass::Instance.ActiveTabIndex))
		{
			return false;
		}
		Point2D clientPoint{};
		if (WWMouseClass::Instance && WWMouseClass::Instance->GetCoords(&clientPoint))
		{
			const RectangleStruct bounds = DSurface::SidebarBounds;
			return clientPoint.X >= bounds.X && clientPoint.X < bounds.X + bounds.Width
				&& clientPoint.Y >= bounds.Y && clientPoint.Y < bounds.Y + bounds.Height;
		}
		HWND hwnd = Game::hWnd;
		POINT point{};
		if (!hwnd || !GetCursorPos(&point) || !ScreenToClient(hwnd, &point))
		{
			return false;
		}
		const RectangleStruct bounds = DSurface::SidebarBounds;
		return point.x >= bounds.X && point.x < bounds.X + bounds.Width
			&& point.y >= bounds.Y && point.y < bounds.Y + bounds.Height;
	}

	void ScrollActiveTab(int delta)
	{
		if (false)
		{
			return;
		}
		const int tab = SidebarClass::Instance.ActiveTabIndex;
		if (!TabOverrideActive(tab))
		{
			return;
		}
		const int rows = VisibleRows();
		const int maxTop = std::max(0,
			(static_cast<int>(Tabs[tab].Slots.size()) + 1) / 2 - rows);
		const int next = std::clamp(Tabs[tab].TopRow + delta, 0, maxTop);
		if (next == Tabs[tab].TopRow)
		{
			return;
		}
		Tabs[tab].TopRow = next;
		RefreshLayout();
		RequestNativeSidebarBackgroundRedraw();
	}

	SkillButton* ButtonAt(int tab, const Point2D& point)
	{
		if (!TabOverrideActive(tab))
		{
			return nullptr;
		}
		for (const Slot& slot : Tabs[tab].Slots)
		{
			SkillButton* button = slot.Button;
			if (button && button->Button && button->LayoutVisible
				&& point.X >= button->X && point.X < button->X + button->Width
				&& point.Y >= button->Y && point.Y < button->Y + button->Height)
			{
				return button;
			}
		}
		return nullptr;
	}

	bool HitTest(const Point2D& point)
	{
		if (false)
		{
			return false;
		}
		return ButtonAt(SidebarClass::Instance.ActiveTabIndex, point) != nullptr;
	}

	void QueueClick(const Point2D& point, GadgetFlag flags)
	{
		PendingPoint = point;
		PendingFlags = flags;
		PendingTab = true ? SidebarClass::Instance.ActiveTabIndex : -1;
		HasPendingClick = true;
	}

	void ProcessPendingClick()
	{
		if (!HasPendingClick)
		{
			return;
		}
		HasPendingClick = false;
		if (false
			|| PendingTab != SidebarClass::Instance.ActiveTabIndex)
		{
			return;
		}
		HandleClickAt(PendingPoint, PendingFlags);
	}

	bool UpdateHover()
	{
		if (false || !WWMouseClass::Instance)
		{
			return false;
		}
		Point2D point{};
		if (!WWMouseClass::Instance->GetCoords(&point))
		{
			return false;
		}
		if (SkillButton* button = ButtonAt(SidebarClass::Instance.ActiveTabIndex, point))
		{
			SkillUIManager::Instance.SetCurrentButton(button);
			return true;
		}
		return false;
	}

	bool HandleClickAt(const Point2D& point, GadgetFlag flags)
	{
		if (false)
		{
			return false;
		}
		if (SkillButton* button = ButtonAt(SidebarClass::Instance.ActiveTabIndex, point))
		{
			button->Action(flags, nullptr, KeyModifier::None);
			return true;
		}
		return false;
	}

	bool HandleClick()
	{
		if (false || !WWMouseClass::Instance)
		{
			return false;
		}
		Point2D point{};
		if (!WWMouseClass::Instance->GetCoords(&point))
		{
			return false;
		}
		const GadgetFlag flags = SkillInputSnapshot::IsRightMouseDownNow()
			? GadgetFlag::RightPress : GadgetFlag::LeftPress;
		return HandleClickAt(point, flags);
	}

	void Reset()
	{
		for (TabState& tab : Tabs)
		{
			tab = {};
		}
		LastRenderedActiveTab = -1;
		HasPendingClick = false;
		PendingTab = -1;
		SidebarDirty = true;
		LastAnimatedCheckLogicFrame = -1;
		LastSyncedTooltipButtonId = 0;
		LastSyncedTooltipMousePos = { -1, -1 };
		LastSyncedTooltipLogicFrame = -1;
		LastSyncedTooltipText.clear();
		TooltipOwnedOnSidebar = false;
	}

	void Invalidate()
	{
		Reset();
		RequestNativeSidebarBackgroundRedraw();
	}

	void Rebuild()
	{
		std::array<int, 4> prevTopRows{};
		std::array<size_t, 4> prevSlotCounts{};
		std::array<bool, 4> prevActive{};
		for (int i = 0; i < 4; ++i)
		{
			prevTopRows[i] = Tabs[i].TopRow;
			prevSlotCounts[i] = Tabs[i].Slots.size();
			prevActive[i] = Tabs[i].Active;
		}

		Reset();
		ClearPanelSidebarFlags();
		HasPendingClick = false;
		for (const SkillPanel& panel : SkillUIManager::Instance.GetPanels())
		{
			if (panel.Presentation != SkillPanelPresentation::Sidebar)
			{
				continue;
			}
			const SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
			if (group && group->HasNonGlobalMember && !DynamicSetOf(panel))
			{
				continue;
			}
			for (SkillButton* button : panel.Buttons)
			{
				if (!button || !button->Button
					|| (button->Button->Action != CommandAction::CastSkill
						&& button->Button->Action != CommandAction::EjectPassenger))
				{
					continue;
				}
				const int tabIndex = ResolveTab(panel, button->Button);
				if (tabIndex < 0 || tabIndex >= 4)
				{
					continue;
				}
				Tabs[tabIndex].Active = true;
				Tabs[tabIndex].Slots.push_back(Slot{
					button->Button->SkillId, panel.Id, button->Button, button, tabIndex });
			}
		}

		const int rows = VisibleRows();
		for (int t = 0; t < 4; ++t)
		{
			const int maxTop = std::max(0,
				(static_cast<int>(Tabs[t].Slots.size()) + 1) / 2 - rows);
			Tabs[t].TopRow = std::clamp(prevTopRows[t], 0, maxTop);
		}

		LayoutPanels();

		if (SidebarClass* sidebar = &SidebarClass::Instance)
		{
			const int activeTab = sidebar->ActiveTabIndex;
			if (activeTab >= 0 && activeTab < 4
				&& (prevActive[activeTab] != Tabs[activeTab].Active
					|| prevSlotCounts[activeTab] != Tabs[activeTab].Slots.size()
					|| prevTopRows[activeTab] != Tabs[activeTab].TopRow))
			{
				RequestNativeSidebarBackgroundRedraw();
			}
		}
	}

	const std::array<TabState, 4>& GetTabs()
	{
		return Tabs;
	}

	namespace
	{
		uint64_t HashSlotInfoSnapshot(const SkillPanel& panel, const CommandButtonData& btnData)
		{
			(void)panel;
			(void)btnData;
			return 0;
		}
	}

	bool TabHasAnimatedVisibleSlots(int activeTab)
	{
		if (activeTab < 0 || activeTab >= 4)
		{
			return false;
		}
		const int currentFrame = static_cast<int>(Unsorted::CurrentFrame);
		if (currentFrame == LastAnimatedCheckLogicFrame)
		{
			return false;
		}
		LastAnimatedCheckLogicFrame = currentFrame;

		bool anyChanged = false;
		for (const Slot& slot : Tabs[activeTab].Slots)
		{
			SkillButton* button = slot.Button;
			if (!button || !button->Button || !button->LayoutVisible)
			{
				continue;
			}
			const SkillTypeData* skill = SkillTypeRegistry::Get(slot.SkillId);
			if (!skill)
			{
				continue;
			}
			ButtonRuntime* runtime = button->Runtime();
			const SkillAggregate* agg = runtime ? &runtime->Aggregate : nullptr;
			const SkillClockState clock = button->ComputeClock(agg, skill);
			if (clock.Remain > 0 || (clock.Production && clock.Remain >= 0))
			{
				return true;
			}
		}
		return anyChanged;
	}

	void DrawActiveTab(int activeTab)
	{
		if (activeTab < 0 || activeTab >= 4)
		{
			return;
		}
		const auto& slots = Tabs[activeTab].Slots;
		std::vector<uint64_t> drawnPanels{};
		drawnPanels.reserve(4);
		for (const Slot& slot : slots)
		{
			if (!slot.PanelId
				|| std::find(drawnPanels.begin(), drawnPanels.end(), slot.PanelId) != drawnPanels.end())
			{
				continue;
			}
			drawnPanels.push_back(slot.PanelId);
			SkillPanel* panel = SkillUIManager::Instance.FindPanelById(slot.PanelId);
			if (panel && panel->Bar && panel->Bar->SidebarSurface)
			{
				panel->Bar->DrawBackground();
			}
		}
		for (const Slot& slot : slots)
		{
			SkillButton* button = slot.Button;
			if (button && button->Button && button->LayoutVisible)
			{
				button->Draw(true);
			}
		}
	}
}

void OriginalSidebar::SyncSkillTooltip()
{
	CCToolTip* toolTip = CCToolTip::Instance;
	if (!toolTip)
	{
		return;
	}
	static ToolTip tip{};
	SkillButton* current = SkillUIManager::Instance.GetCurrentButton();
	if (!toolTip->IsActive || !current || !current->Button || !current->SidebarSurface)
	{
		if (toolTip->CurrentToolTip == &tip)
		{
			toolTip->CurrentToolTip = nullptr;
		}
		if (TooltipOwnedOnSidebar)
		{
			TooltipOwnedOnSidebar = false;
			LastSyncedTooltipButtonId = 0;
			LastSyncedTooltipText.clear();
			RequestNativeSidebarBackgroundRedraw();
		}
		return;
	}

	Point2D mousePos{ -1, -1 };
	if (WWMouseClass::Instance)
	{
		WWMouseClass::Instance->GetCoords(&mousePos);
	}
	const int logicFrame = static_cast<int>(Unsorted::CurrentFrame);
	const bool buttonChanged = current->ButtonId != LastSyncedTooltipButtonId;
	const bool mouseMoved = mousePos.X != LastSyncedTooltipMousePos.X
		|| mousePos.Y != LastSyncedTooltipMousePos.Y;

	bool textChanged = false;
	if (buttonChanged || logicFrame != LastSyncedTooltipLogicFrame)
	{
		LastSyncedTooltipLogicFrame = logicFrame;
		const wchar_t* rawText = current->GetTooltipText();
		const wchar_t* safeText = rawText ? rawText : L"";
		if (LastSyncedTooltipText != safeText)
		{
			LastSyncedTooltipText = safeText;
			textChanged = true;
		}
	}

	tip.GadgetID = 500;
	tip.Bounds = { current->X, current->Y, current->Width, current->Height };
	tip.Text = nullptr;
	tip.field_18 = false;
	toolTip->CurrentToolTip = &tip;

	if (!TooltipOwnedOnSidebar || buttonChanged || mouseMoved || textChanged)
	{
		const bool hadSidebarTip = TooltipOwnedOnSidebar;
		TooltipOwnedOnSidebar = true;
		LastSyncedTooltipButtonId = current->ButtonId;
		LastSyncedTooltipMousePos = mousePos;
		toolTip->Process();
		if (hadSidebarTip)
		{
			RequestNativeSidebarBackgroundRedraw();
		}
	}
}

DEFINE_HOOK(0x6AAD23, OriginalSidebar_NativeClickRelay, 0x6)
{
	if (false
		|| !OriginalSidebar::TabOverrideActive(SidebarClass::Instance.ActiveTabIndex))
	{
		return 0;
	}

	// SelectClass::Action(unsigned flags, KeyNumType& key, int modifier)
	// Prologue at 0x6AAD00 did `sub esp, 9Ch; push edi`, so `flags` is at [esp + 0xA4].
	// SelectButton includes LEFTUP (hover); only forward actual press events, and
	// always skip native SelectClass::Action while this tab is overridden.
	const int rawFlags = R->Stack<int>(0xA4);
	const int leftPress = static_cast<int>(GadgetFlag::LeftPress);
	const int rightPress = static_cast<int>(GadgetFlag::RightPress);
	if ((rawFlags & (leftPress | rightPress)) != 0 && WWMouseClass::Instance)
	{
		Point2D point{};
		if (WWMouseClass::Instance->GetCoords(&point))
		{
			const GadgetFlag pressFlag = (rawFlags & rightPress) != 0
				? GadgetFlag::RightPress : GadgetFlag::LeftPress;
			OriginalSidebar::HandleClickAt(point, pressFlag);
		}
	}
	return 0x6AAD14;
}

DEFINE_HOOK(0x6A6FDF, OriginalSidebar_SkipNativeStrip, 0x5)
{
	SidebarClass* sidebar = &SidebarClass::Instance;
	if (!sidebar)
	{
		return 0;
	}

	const int tab = sidebar->ActiveTabIndex;
	if (tab < 0 || tab >= 4
		|| !OriginalSidebar::TabOverrideActive(tab))
	{
		if (OriginalSidebar::LastRenderedActiveTab != -1)
		{
			OriginalSidebar::LastRenderedActiveTab = -1;
			OriginalSidebar::ClearPanelSidebarFlags();
			OriginalSidebar::SyncSkillTooltip();
		}
		return 0;
	}

	// 原调用点 0x6A6FC4 push 的参数仍在栈顶。跳过原 call 时必须丢弃它。
	R->ESP(R->ESP() + 4);
	sidebar->Tabs[tab].NeedsRedraw = true;

	if (!sidebar->IsSidebarActive)
	{
		return 0x6A6FE4;
	}

	if (tab != OriginalSidebar::LastRenderedActiveTab)
	{
		OriginalSidebar::LastRenderedActiveTab = tab;
		OriginalSidebar::RefreshLayout();
		OriginalSidebar::RequestNativeSidebarBackgroundRedraw();
	}

	OriginalSidebar::SyncSkillTooltip();

	bool& isToBlitSidebar = Make_Global<bool>(0xB0B518);
	const bool shouldDraw = isToBlitSidebar
		|| sidebar->SidebarNeedsRedraw
		|| sidebar->SidebarBackgroundNeedsRedraw
		|| OriginalSidebar::SidebarDirty
		|| OriginalSidebar::TabHasAnimatedVisibleSlots(tab);
	if (shouldDraw)
	{
		OriginalSidebar::SidebarDirty = false;
		OriginalSidebar::DrawActiveTab(tab);
		isToBlitSidebar = true;
	}
	return 0x6A6FE4;
}

namespace OriginalSidebar
{
	static bool s_SkipCurrentWheelScroll = false;

	bool HandleMouseWheel(WPARAM wParam)
	{
		s_SkipCurrentWheelScroll = false;
		const int delta = static_cast<short>((static_cast<DWORD>(wParam) >> 16) & 0xFFFFu);
		if (delta == 0 || !SkillUIManager::IsGameplayMouseAllowed())
		{
			return false;
		}
		if (OriginalSidebar::IsCursorOverSidebar())
		{
			const int tab = SidebarClass::Instance.ActiveTabIndex;
			if (OriginalSidebar::TabOverrideActive(tab))
			{
				s_SkipCurrentWheelScroll = true;
			}
			OriginalSidebar::ScrollActiveTab(delta > 0 ? -1 : 1);
			SkillUIManager::Instance.RefreshHoverButton();
			return s_SkipCurrentWheelScroll;
		}
		if (WWMouseClass::Instance)
		{
			Point2D point{};
			if (WWMouseClass::Instance->GetCoords(&point))
			{
				if (SkillUIManager::Instance.ScrollPanelAt(point, delta > 0 ? -1 : 1))
				{
					s_SkipCurrentWheelScroll = true;
					SkillUIManager::Instance.RefreshHoverButton();
					return true;
				}
			}
		}
		return false;
	}

	bool ShouldSkipNativeWheelScroll()
	{
		const bool skip = s_SkipCurrentWheelScroll;
		s_SkipCurrentWheelScroll = false;
		return skip;
	}
}
