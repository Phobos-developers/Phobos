#pragma once

#include "SkillUI.h"
#include "SkillValidate.h"
#include "OriginalSidebar.h"
#include <Ext/Skill/SkillAdapter.h>
#include <Ext/Skill/SkillPlacement.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <Windows.h>

#include <AircraftClass.h>
#include <BuildingClass.h>
#include <BuildingTypeClass.h>
#include <CCToolTip.h>
#include <ColorScheme.h>
#include <DisplayClass.h>
#include <Drawing.h>
#include <FileFormats/SHP.h>
#include <FileSystem.h>
#include <InfantryClass.h>
#include <MessageListClass.h>
#include <MouseClass.h>
#include <ObjectClass.h>
#include <PCX.h>
#include <ScenarioClass.h>
#include <StringTable.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <UnitClass.h>
#include <Unsorted.h>
#include <VocClass.h>
#include <VoxClass.h>
#include <WWMouseClass.h>

#include <Ext/Skill/CommandUI.h>
#include <Ext/Skill/SkillCastEvent.h>
#include <Ext/Skill/SkillStatus.h>
#include <Ext/Skill/SkillTypeData.h>
#include <Utilities/Debug.h>
#include <Utilities/Macro.h>

struct ResolvedClick
{
	Point2D MousePoint{ -1, -1 };
	CellStruct Cell{};
	CoordStruct Location{};
	ObjectClass* Object = nullptr;
	bool Valid = false;
	bool FromEngine = false;
};

namespace SkillUIDetail
{
	// Overlay & click-resolution cache (SkillUIOverlay.cpp)
	void ClearSkillPreviewResourceCache();
	void ResetRangeCircleGeometryCache();
	void InvalidateFrameResolvedClick();
	const ResolvedClick& GetFrameResolvedClick();
	CellStruct ResolveClickCellFromMouse();

	// Gadget & palette assets (SkillUIGadgets.cpp)
	void ClearPanelPaletteCache();
	ConvertClass* LookupPanelPalette(const std::string& name);
	ConvertClass* GetPanelPalette(const std::string& name);
	void EnsurePanelAssets(CommandSetData* set);
	void EnsurePanelAssets(const std::vector<CommandSetData*>& sets);

	// Core cursor, contribution & unit/set matching helpers (SkillUI.cpp)
	void ResetCustomCursorsCache();
	MouseCursorType SkillCursorInRange(const SkillTypeData* skill);
	MouseCursorType SkillCursorOutOfRange(const SkillTypeData* skill);
	MouseCursorType SkillCursorNoCast(const SkillTypeData* skill);

	bool IsCommandButtonVisible(CommandButtonData* button, SkillStatus* ownerStatus, bool hasParentSet);
	CommandButtonData* PickSlotButton(const std::vector<std::string>& ids, SkillStatus* status, bool hasParentSet);

	SkillContribution BuildContribution(TechnoClass* unit, SkillStatus* status,
		uint64_t skillId, SkillRuntime* runtime, const SkillTypeData* data);
	SkillAggregate BuildButtonAggregate(
		const ButtonRuntime& button, uint64_t skillId);

	int CountContainerMembers(const TechnoClass* unit);
	bool IsPotentialContainerTechno(const TechnoClass* unit);
	const std::vector<std::string>& EffectiveDefaultPassengerSets();
	bool UnitOwnsCommandSet(TechnoClass* unit, const CommandSetData* set);
	bool UnitHasRevealSet(TechnoClass* unit);
	bool IsPanelUnit(TechnoClass* unit);
	bool IsLocalPanelUnit(TechnoClass* unit);
	bool UnitMatchesSet(TechnoClass* unit, const CommandSetData* set);
	bool UnitMatchesPanelSets(TechnoClass* unit, const std::vector<CommandSetData*>& sets);
	bool SetHasVisibleContribution(TechnoClass* unit, CommandSetData* set);
	std::string NormalizeGroupId(const std::string& value);

	// Targeting & caster selection helpers (SkillUITargeting.cpp)
	bool IsEligibleCaster(SkillStatus* status, uint64_t skillId, bool placement = false);
	std::vector<TechnoClass*> ResolveUnitKeys(const std::vector<UnitKey>& keys);
	std::vector<UnitKey> MakeUnitKeys(const std::vector<TechnoClass*>& units);
	bool RetargetPendingCasters(const SkillTypeData* data,
		const std::vector<TechnoClass*>& pool, uint8_t kind,
		const CellStruct& cell, TargetClass target);
	bool RetargetPendingCasters(const SkillTypeData* data,
		const std::vector<UnitKey>& pool, uint8_t kind,
		const CellStruct& cell, TargetClass target);
	TechnoClass* ChooseCasterFromPool(const SkillTypeData* skill,
		const std::vector<TechnoClass*>& pool, const CellStruct& cell, TechnoClass* exclude,
		bool placement = false);
	TechnoClass* ChooseCasterFromPool(const SkillTypeData* skill,
		const std::vector<UnitKey>& pool, const CellStruct& cell, TechnoClass* exclude,
		bool placement = false);
	TechnoClass* ChooseQueuedCaster(const SkillTypeData* skill,
		const std::vector<TechnoClass*>& pool, const CellStruct& cell);
	TechnoClass* ChooseQueuedCaster(const SkillTypeData* skill,
		const std::vector<UnitKey>& pool, const CellStruct& cell);
	void FilterCasterUnits(const SkillTypeData* skill,
		std::vector<TechnoClass*>& units, const CellStruct& cell);
	void FilterCasterUnits(const SkillTypeData* skill,
		std::vector<UnitKey>& units, const CellStruct& cell);

	// Small stateless inline helpers
	inline int ClampInt(int value, int minValue, int maxValue)
	{
		return std::max(minValue, std::min(value, maxValue));
	}

	inline bool TryResolveScreenPosition(const CommandSetData* set, int width, int height, int& x, int& y)
	{
		if (!set)
		{
			return false;
		}
		const RectangleStruct& view = DSurface::ViewBounds;
		return SkillLogic::ResolveScreenAnchorOrigin(
			set->ScreenAnchor, view.X, view.Y, view.Width, view.Height,
			set->X, set->Y, width, height, x, y);
	}

	using GScreenButtonFn = bool(__thiscall*)(GScreenClass*, GadgetClass*);
	inline const GScreenButtonFn GScreenAddButton = reinterpret_cast<GScreenButtonFn>(0x4F4410);
	inline const GScreenButtonFn GScreenRemoveButton = reinterpret_cast<GScreenButtonFn>(0x4F4450);

	inline void ClearGadgetReferences(GadgetClass* gadget)
	{
		if (!gadget)
		{
			return;
		}
		GadgetClass*& currentOver = *reinterpret_cast<GadgetClass**>(0x8B3E94);
		if (currentOver == gadget)
		{
			currentOver = nullptr;
		}
		SkillUIManager::Instance.ClearCurrentGadget(gadget);
	}

	inline bool IsGameWindowForeground()
	{
		HWND mainWnd = Game::hWnd;
		if (!mainWnd)
		{
			return Game::IsFocused;
		}
		HWND fg = GetForegroundWindow();
		return fg != nullptr && (fg == mainWnd || IsChild(mainWnd, fg) != FALSE);
	}

	inline int ResolveExplicitOrOverrideTab(const SkillPanel& panel, const CommandButtonData* button)
	{
		if (button && button->OverrideGoTo >= 0 && button->OverrideGoTo < 4)
		{
			return button->OverrideGoTo;
		}
		if (panel.Set && panel.Set->OriginalTab >= 0 && panel.Set->OriginalTab < 4)
		{
			return panel.Set->OriginalTab;
		}
		const SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
		if (group && group->OriginalTab >= 0 && group->OriginalTab < 4)
		{
			return group->OriginalTab;
		}
		if (SkillUIManager::PanelOverrideActive(panel))
		{
			return 0;
		}
		return -1;
	}
}
