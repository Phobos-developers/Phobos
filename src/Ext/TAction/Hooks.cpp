#include "Body.h"

#include <Ext/Anim/Body.h>
#include <Ext/Scenario/ScenarioLightingState.h>

DEFINE_HOOK(0x6DD8B0, TActionClass_Execute, 0x6)
{
	GET(TActionClass*, pThis, ECX);
	GET_STACK(HouseClass*, pHouse, 0x4);
	GET_STACK(ObjectClass*, pObject, 0x8);
	GET_STACK(TriggerClass*, pTrigger, 0xC);
	GET_STACK(CellStruct const*, pLocation, 0x10);

	bool handled;

	R->AL(TActionExt::Execute(pThis, pHouse, pObject, pTrigger, *pLocation, handled));

	return handled ? 0x6DD910 : 0;
}

// Bugfix: TAction 125 Build At could neither display the buildups nor be AI-repairable in singleplayer mode
// Sep 9, 2025 - Starkku: Fixed issues with buildups potentially ending up in infinite loops etc.
// A separate issue remains where buildup sequence will interrupt if building's house changes mid-buildup,
// but this applies to all buildings and not just ones created through the trigger.
// Also restored Param3 to control the buildup display, only this time it is inverted (set to >0 to disable buildups).
DEFINE_HOOK(0x6E427D, TActionClass_CreateBuildingAt, 0x9)
{
	GET(TActionClass*, pThis, ESI);
	GET(BuildingTypeClass*, pBuildingType, ECX);
	GET(HouseClass*, pHouse, EDI);
	REF_STACK(CoordStruct, coord, STACK_OFFSET(0x24, -0x18));

	const bool playBuildup = pBuildingType->LoadBuildup();
	bool created = false;

	if (auto const pBuilding = static_cast<BuildingClass*>(pBuildingType->CreateObject(pHouse)))
	{
		// Set before unlimbo cause otherwise it will call BuildingClass::Place.
		pBuilding->QueueMission(Mission::Construction, false);
		pBuilding->NextMission();

		if (!pBuilding->ForceCreate(coord))
		{
			pBuilding->UnInit();
		}
		else
		{
			// Reset mission and build state if we're not going to play buildup afterwards.
			if (!playBuildup)
			{
				pBuilding->BeginMode(BStateType::Idle);
				pBuilding->QueueMission(Mission::Guard, false);
				pBuilding->NextMission();
				pBuilding->Place(false); // Manually call this now.
			}

			if (SessionClass::IsCampaign() && !pHouse->IsControlledByHuman())
				pBuilding->ShouldRebuild = pThis->Param4 > 0;

			created = true;
		}
	}

	R->AL(created);
	return 0x6E42C1;
}

#pragma region RetintFix

// Bugfix, #429 / #1876: Replace vanilla Retint Red/Green/Blue actions (0x6E2E60/B0/F00) and coalesce consecutive ones
// in the same trigger chain so a multi-channel retint only recomputes palettes and terrain drawers once.
template <int TintStruct::* Channel>
static bool __fastcall TActionClass_Retint(TActionClass* const pThis, void*, HouseClass*, ObjectClass*, TriggerClass*, CellStruct const&)
{
	ScenarioClass::Instance->NormalLighting.Tint.*Channel = pThis->Value;

	if (const auto next = pThis->NextAction;
		!next || next->ActionKind < TriggerAction::RetintRed || next->ActionKind > TriggerAction::RetintBlue)
	{
		ScenarioLightingState::ApplyRetint();
	}

	return true;
}

DEFINE_JUMP(LJMP, 0x6E2E60, GET_OFFSET(&TActionClass_Retint<&TintStruct::Red>));
DEFINE_JUMP(LJMP, 0x6E2EB0, GET_OFFSET(&TActionClass_Retint<&TintStruct::Green>));
DEFINE_JUMP(LJMP, 0x6E2F00, GET_OFFSET(&TActionClass_Retint<&TintStruct::Blue>));

// Newly constructed LightConvertClass drawers inherit active SW tint state from ScenarioClass even if ApplyRetint
// already exited SW tint on Array[0]; sync them via UpdateColors(-1, -1, -1, false) (keeps Color1, clears Tinted).
DEFINE_HOOK(0x544F7F, LightConvertClass_InitLightConvert_SyncTint, 0x5)
{
	GET(LightConvertClass* const, pNewDrawer, ESI);
	const auto& drawers = LightConvertClass::Array;
	if (pNewDrawer->Tinted && drawers.Count > 0 && !drawers[0]->Tinted)
		pNewDrawer->UpdateColors(-1, -1, -1, false);
	return 0;
}

// Implement vanilla stub IsometricTileTypeClass::Free_Unused_Drawers (0x544FF0) so unreferenced drawers do not leak.
DEFINE_FUNCTION_JUMP(LJMP, 0x544FF0, ScenarioLightingState::FreeUnusedTerrainDrawers);

#pragma endregion

DEFINE_HOOK(0x6E2368, TActionClass_PlayAnimAt, 0x7)
{
	enum { SkipGameCode = 0x6E236F };

	GET(TActionClass*, pThis, ESI);
	GET(AnimClass*, pAnim, EAX);
	GET_STACK(HouseClass*, pHouse, STACK_OFFSET(0x18, 0x4));

	AnimExt::SetAnimOwnerHouseKind(pAnim, pHouse, nullptr, false, true);
	pAnim->IsInert = !pThis->Param3;

	return SkipGameCode;
}

// Enable InGameMovie TAction in non-campaign mode.
DEFINE_JUMP(LJMP, 0x5BF3B0, 0x5BF3BD);
DEFINE_JUMP(LJMP, 0x5BF2BB, 0x5BF2C1); // Func unused in vanilla, but maybe someone will use it.
