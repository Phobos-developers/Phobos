#include <BuildingClass.h>
#include <DisplayClass.h>
#include <EventClass.h>
#include <FootClass.h>
#include <HouseClass.h>
#include <InfantryClass.h>
#include <MouseClass.h>
#include <Unsorted.h>
#include <cstddef>
#include <Helpers/Macro.h>

#include <Ext/Skill/CommandUI.h>
#include <Ext/Skill/OriginalSidebar.h>
#include <Ext/Skill/SkillApi.h>
#include <Ext/Skill/SkillStatus.h>
#include <Ext/Skill/SkillTypeData.h>
#include <Ext/Skill/SkillUI.h>
#include <Ext/Skill/SkillUiBus.h>
#include <Ext/Techno/Body.h>
#include <Utilities/Macro.h>

// Selection change notifications
DEFINE_HOOK(0x5F44A0, SelectionClass_Deselect_SkillUI, 0xA)
{
	SkillUIManager::NotifySelectionChanged();
	return 0;
}

DEFINE_HOOK(0x5F4520, SelectionClass_Select_SkillUI, 0x6)
{
	SkillUIManager::NotifySelectionChanged();
	return 0;
}

// ScrollClass::Message_Handler (0x6930A0) -> WM_LBUTTONDOWN branch, immediately
// after Resolve_Point (0x692300) succeeded.
DEFINE_HOOK(0x69317D, ScrollClass_WM_LButtonDown_SkillUI, 0x8)
{
	enum { BreakSwitch = 0x693408 };

	if (SkillUIManager::Instance.IsMouseOver())
	{
		return BreakSwitch;
	}

	if (SkillUIManager::Instance.IsTargeting())
	{
		const CellStruct cell = R->Stack<CellStruct>(0x8);
		ObjectClass* const object = R->Stack<ObjectClass*>(0x2C);
		SkillUIManager::Instance.RecordResolvedTargetingClick(cell, object);
		return BreakSwitch;
	}

	return 0;
}

// ScrollClass::Message_Handler (0x6930A0) -> WM_RBUTTONDOWN branch.
DEFINE_HOOK(0x69330E, ScrollClass_WM_RButtonDown_SkillUI, 0x6)
{
	enum { BreakSwitch = 0x693408 };

	if (SkillUIManager::Instance.IsMouseOver())
	{
		return BreakSwitch;
	}

	return 0;
}

// Keyboard_Process (0x55DEE0) -> ESC cancels active skill targeting / placement.
DEFINE_HOOK(0x55E07E, KeyboardProcess_EscCancelTargeting_SkillUI, 0x5)
{
	enum { SkipQueueOptions = 0x55E083 };
	static bool swallowNextEscRelease = false;

	const int* const pInput = R->EBP<const int*>();
	const bool isRelease = pInput && ((*pInput & 0x0800) != 0);
	if (isRelease)
	{
		if (swallowNextEscRelease)
		{
			swallowNextEscRelease = false;
			return SkipQueueOptions;
		}
		return 0;
	}

	if (SkillUIManager::Instance.IsTargeting())
	{
		swallowNextEscRelease = true;
		SkillUIManager::Instance.CancelActiveTargetingFromRightClick();
		MouseClass::Instance.UpdateCursor(MouseCursorType::Default, false);
		return SkipQueueOptions;
	}

	swallowNextEscRelease = false;
	return 0;
}

// GScreenClass::Render (0x4F4480) entry -> update SkillUI panels and hotkeys per render frame.
DEFINE_HOOK(0x4F4480, GScreenClass_Render_Update_SkillUI, 0x8)
{
	SkillUIManager::OnGScreenRender();
	return 0;
}

// GScreenClass::Render -> right before GScreenClass::Buttons->Draw_All(false).
DEFINE_HOOK(0x4F4547, GScreenClass_Render_BeforeButtons_SkillUI, 0x6)
{
	SkillUIManager::Instance.RenderTacticalOverlays();
	return 0;
}

DEFINE_HOOK(0x4AAE90, DisplayClass_MouseLeftUp_SkillUI, 0x8)
{
	enum { SkipHoverCursor = 0x4AB796 };

	if (SkillUIManager::Instance.IsTargeting())
	{
		return SkipHoverCursor;
	}

	if (SkillUIManager::Instance.IsMouseOver())
	{
		MouseClass::Instance.UpdateCursor(MouseCursorType::Default, false);
		return SkipHoverCursor;
	}

	return 0;
}

DEFINE_HOOK(0x4AB9B0, DisplayClass_MouseLeftRelease_SkillUI, 0x6)
{
	enum { SkipLeftRelease = 0x4AC2A7 };

	GET(DisplayClass*, pThis, ECX);
	const bool targeting = SkillUIManager::Instance.IsTargeting();
	const bool suppressed = SkillUIManager::Instance.ConsumeSuppressClick();
	if (targeting || suppressed)
	{
		if (pThis->LeftPressAndDraggingRectangle)
		{
			reinterpret_cast<void(__thiscall*)(DisplayClass*)>(0x4AEAD0)(pThis);
		}
		pThis->unknown_bool_11D0 = false;
		return SkipLeftRelease;
	}

	if (SkillUIManager::Instance.IsMouseOver())
	{
		if (pThis->LeftPressAndDraggingRectangle)
		{
			R->Stack<ObjectClass*>(0xC, nullptr);
			R->Stack<Action>(0x10, Action::None);
			return 0;
		}
		pThis->unknown_bool_11D0 = false;
		return SkipLeftRelease;
	}

	return 0;
}

DEFINE_HOOK(0x4AAD30, DisplayClass_MouseRightRelease_SkillUI, 0xA)
{
	enum { SkipRightRelease = 0x4AAE84 };

	if (SkillUIManager::Instance.IsMouseOver()
		|| SkillUIManager::Instance.ConsumeSuppressRightRelease())
	{
		return SkipRightRelease;
	}

	if (SkillUIManager::Instance.IsTargeting())
	{
		SkillUIManager::Instance.CancelActiveTargetingFromRightClick();
		MouseClass::Instance.UpdateCursor(MouseCursorType::Default, false);
		return SkipRightRelease;
	}

	return 0;
}

// EventClass::Execute (0x4C6CB0, prologue `sub esp, 370h` = 6 bytes).
DEFINE_HOOK(0x4C6CB0, EventClass_Execute_CancelPendingSkill, 0x6)
{
	GET(EventClass*, pEvent, ECX);
	if (!pEvent)
	{
		return 0;
	}

	TechnoClass* techno = nullptr;
	bool isStopIdle = false;
	switch (pEvent->Type)
	{
	case EventType::MegaMission:
		if (pEvent->MegaMission.PlanningState != PlanningOrderState::None)
		{
			return 0;
		}
		techno = pEvent->MegaMission.Whom.As_Techno();
		break;
	case EventType::MegaMissionF:
		techno = pEvent->MegaMissionF.Whom.As_Techno();
		break;
	case EventType::Idle:
		isStopIdle = true;
		techno = pEvent->Idle.Whom.As_Techno();
		break;
	case EventType::Scatter:
		techno = pEvent->Scatter.Whom.As_Techno();
		break;
	case EventType::Deploy:
		techno = pEvent->Deploy.Whom.As_Techno();
		break;
	default:
		return 0;
	}

	if (SkillStatus* status = SkillStatus::From(techno))
	{
		if (isStopIdle)
		{
			status->OnStopOrder();
		}
		else
		{
			status->OnNewOrder();
		}
	}
	else if (isStopIdle)
	{
		if (BuildingClass* bld = abstract_cast<BuildingClass*>(techno))
		{
			if (bld->IsAlive && !bld->InLimbo
				&& bld->CurrentMission != Mission::Construction
				&& bld->CurrentMission != Mission::Selling)
			{
				bld->SetTarget(nullptr);
				if (bld->CurrentMission == Mission::Attack
					|| bld->QueuedMission == Mission::Attack)
				{
					bld->QueueMission(Mission::Guard, false);
					bld->NextMission();
				}
			}
		}
	}
	return 0;
}

namespace
{
	static_assert(offsetof(TechnoClass, Passengers) == 0x114,
		"TechnoClass::Passengers offset must match gamemd.exe (0x114)");

	inline TechnoClass* TransportFromPassengers(PassengersClass* cargo)
	{
		return cargo
			? reinterpret_cast<TechnoClass*>(
				reinterpret_cast<uintptr_t>(cargo) - offsetof(TechnoClass, Passengers))
			: nullptr;
	}

	inline bool IsPassengerOf(PassengersClass* cargo, FootClass* candidate)
	{
		if (!cargo || !candidate)
		{
			return false;
		}
		for (const FootClass* p = cargo->FirstPassenger; p;
			p = abstract_cast<FootClass*>(p->NextObject))
		{
			if (p == candidate)
			{
				return true;
			}
		}
		return false;
	}
}

// CargoClass::Attach (0x4733A0, prologue `push esi; mov esi, [esp+8]` = 5 bytes)
DEFINE_HOOK(0x4733A0, PassengersClass_Attach_SkillUI, 0x5)
{
	GET(PassengersClass*, pCargo, ECX);
	GET_STACK(FootClass*, pPassenger, 0x4);
	if (TechnoClass* transport = TransportFromPassengers(pCargo))
	{
		if (pPassenger)
		{
			SkillStatus::OnContainerPassengerAttached(transport, pPassenger);
		}
		SkillUIManager::NotifyContainerMembersChanged(transport);
	}
	return 0;
}

// CargoClass::Detach_Object (0x473438, after `eax != nullptr` check = 6 bytes)
DEFINE_HOOK(0x473438, PassengersClass_DetachFirst_SkillUI, 0x6)
{
	GET(PassengersClass*, pCargo, ECX);
	GET(FootClass*, pPassenger, EAX);
	if (TechnoClass* transport = TransportFromPassengers(pCargo))
	{
		SkillStatus::OnContainerPassengerDetached(transport, pPassenger);
		SkillUIManager::NotifyContainerMembersChanged(transport);
	}
	return 0;
}

// CargoClass::Detach (0x4734B0, prologue `push esi; mov esi, [esp+8]` = 5 bytes)
DEFINE_HOOK(0x4734B0, PassengersClass_DetachSpecific_SkillUI, 0x5)
{
	GET(PassengersClass*, pCargo, ECX);
	GET_STACK(FootClass*, pPassenger, 0x4);
	if (pPassenger && IsPassengerOf(pCargo, pPassenger))
	{
		if (TechnoClass* transport = TransportFromPassengers(pCargo))
		{
			SkillStatus::OnContainerPassengerDetached(transport, pPassenger);
			SkillUIManager::NotifyContainerMembersChanged(transport);
		}
	}
	return 0;
}

// InfantryClass::EnterGarrison (0x52293B, right before `building->Occupants.Add(this)` = 6 bytes)
DEFINE_HOOK(0x52293B, InfantryClass_EnterOccupiable_SkillUI, 0x6)
{
	GET(InfantryClass*, pInfantry, ESI);
	GET(BuildingClass*, pBuilding, EBP);
	if (pBuilding && pInfantry)
	{
		SkillStatus::OnContainerOccupantEntering(pBuilding, pInfantry);
		SkillUIManager::NotifyContainerMembersChanged(pBuilding);
	}
	return 0;
}

// BuildingClass::EvacuateOccupants (0x457DE0 = 6 bytes) & KillOccupants (0x4585C0 = 5 bytes)
DEFINE_HOOK(0x457DE0, BuildingClass_EvacuateOccupants_SkillUI, 0x6)
{
	GET(BuildingClass*, pBuilding, ECX);
	if (pBuilding && pBuilding->Occupants.Count > 0)
	{
		if (SkillStatus* status = SkillStatus::From(pBuilding))
		{
			status->RemoveSkillInstancesByChannelSource(SkillChannelSource::Occupant);
		}
		SkillUIManager::NotifyContainerMembersChanged(pBuilding);
	}
	return 0;
}

DEFINE_HOOK(0x4585C0, BuildingClass_KillOccupants_SkillUI, 0x5)
{
	GET(BuildingClass*, pBuilding, ECX);
	if (pBuilding && pBuilding->Occupants.Count > 0)
	{
		if (SkillStatus* status = SkillStatus::From(pBuilding))
		{
			status->RemoveSkillInstancesByChannelSource(SkillChannelSource::Occupant);
		}
		SkillUIManager::NotifyContainerMembersChanged(pBuilding);
	}
	return 0;
}

// BuildingClass::PointerExpired (0x44EAC2, right before `Occupants.Delete(target)` = 6 bytes)
DEFINE_HOOK(0x44EAC2, BuildingClass_PointerExpired_Occupant_SkillUI, 0x6)
{
	GET(BuildingClass*, pBuilding, ESI);
	GET(AbstractClass*, pExpired, EBP);
	if (pBuilding && pExpired && pBuilding->Occupants.Count > 0)
	{
		for (int i = 0; i < pBuilding->Occupants.Count; ++i)
		{
			InfantryClass* occ = pBuilding->Occupants.Items[i];
			if (occ == pExpired)
			{
				if (SkillStatus* status = SkillStatus::From(pBuilding))
				{
					status->RemoveSkillInstancesBySourceUnit(occ->UniqueID);
				}
				SkillUIManager::NotifyContainerMembersChanged(pBuilding);
				break;
			}
		}
	}
	return 0;
}

// Building occupant skill combat integration
DEFINE_HOOK(0x458DD0, BuildingClass_CanOccupyFire_SkillUI, 0x6)
{
	enum { ReturnFalse = 0x458DFC };
	GET(BuildingClass*, pBuilding, ECX);
	if (pBuilding && pBuilding->Occupants.Count > 0
		&& !SkillStatus::BuildingHasAnyNativeFireOccupant(pBuilding))
	{
		return ReturnFalse;
	}
	return 0;
}

DEFINE_HOOK(0x452752, BuildingClass_GetOccupyWeapon_SkillUI, 0x6)
{
	enum { ReturnEax = 0x4527BC };
	GET(BuildingClass*, pBuilding, ESI);
	GET(int, occIdx, EAX);
	if (pBuilding && occIdx >= 0 && occIdx < pBuilding->Occupants.Count
		&& SkillStatus::OccupantSuppressesNativeFire(pBuilding, pBuilding->Occupants.Items[occIdx]))
	{
		for (int step = 1; step < pBuilding->Occupants.Count; ++step)
		{
			const int nextIdx = (occIdx + step) % pBuilding->Occupants.Count;
			if (!SkillStatus::OccupantSuppressesNativeFire(pBuilding, pBuilding->Occupants.Items[nextIdx]))
			{
				pBuilding->FiringOccupantIndex = nextIdx;
				R->EAX(nextIdx);
				return 0;
			}
		}
		static WeaponStruct s_EmptyWeapon{};
		R->EAX(reinterpret_cast<DWORD>(&s_EmptyWeapon));
		return ReturnEax;
	}
	return 0;
}

DEFINE_HOOK(0x44752C, BuildingClass_WhatActionObject_OccupantSkill, 0x6)
{
	GET(BuildingClass*, pBuilding, ESI);
	GET(ObjectClass*, pObject, EBP);
	GET(Action, currentAction, EBX);
	GET_STACK(bool, disallowForce, 0x24);
	if (pBuilding && pObject && pBuilding->Occupants.Count > 0)
	{
		const bool forceFireKey = SkillInputSnapshot::IsForceFireKeyDownNow();
		const Action next = SkillStatus::EvaluateBuildingOccupantWhatActionObject(
			pBuilding, pObject, disallowForce, currentAction, forceFireKey);
		if (next != currentAction)
		{
			R->EBX(static_cast<DWORD>(next));
		}
	}
	return 0;
}

DEFINE_HOOK(0x44776D, BuildingClass_WhatActionCell_OccupantSkill, 0x5)
{
	GET(BuildingClass*, pBuilding, ESI);
	GET(Action, currentAction, EBX);
	GET_STACK(const CellStruct*, pCell, 0x1C);
	GET_STACK(bool, disallowForce, 0x24);
	if (pBuilding && pCell && pBuilding->Occupants.Count > 0)
	{
		const bool forceFireKey = SkillInputSnapshot::IsForceFireKeyDownNow();
		const Action next = SkillStatus::EvaluateBuildingOccupantWhatActionCell(
			pBuilding, *pCell, disallowForce, currentAction, forceFireKey);
		if (next != currentAction)
		{
			R->EBX(static_cast<DWORD>(next));
		}
	}
	return 0;
}

DEFINE_HOOK(0x6F78BD, TechnoClass_InRange_OccupantSkill, 0x6)
{
	if (!R->AL())
	{
		GET(TechnoClass*, pThis, ESI);
		GET(AbstractClass*, pTarget, EBX);
		if (BuildingClass* pBuilding = abstract_cast<BuildingClass*>(pThis))
		{
			if (pBuilding->Occupants.Count > 0
				&& SkillStatus::CanAnyOccupantSkillEngage(pBuilding, pTarget, true, true))
			{
				R->AL(1);
			}
		}
	}
	return 0;
}

DEFINE_HOOK(0x447F10, BuildingClass_CanFire_PureOccupantSkill, 0x5)
{
	enum { ReturnRet0C = 0x448062 };
	GET(BuildingClass*, pBuilding, ECX);
	if (pBuilding && pBuilding->Occupants.Count > 0
		&& !SkillStatus::BuildingHasAnyNativeFireOccupant(pBuilding)
		&& SkillStatus::BuildingHasAnyOccupantSkill(pBuilding))
	{
		GET_STACK(AbstractClass*, pTarget, 0x4);
		GET_STACK(bool, checkRange, 0xC);
		const FireError err = SkillStatus::EvaluateBuildingOccupantSkillCanFire(
			pBuilding, pTarget, checkRange);
		R->EAX(static_cast<DWORD>(err));
		return ReturnRet0C;
	}
	return 0;
}

DEFINE_HOOK(0x447FD9, BuildingClass_CanFire_MixedOccupantSkill, 0x6)
{
	GET(FireError, err, EAX);
	if (err == FireError::ILLEGAL || err == FireError::CANT
		|| err == FireError::RANGE || err == FireError::AMMO)
	{
		GET(BuildingClass*, pBuilding, ESI);
		GET(AbstractClass*, pTarget, EDI);
		GET_STACK(bool, checkRange, 0x18);
		if (pBuilding && pBuilding->Occupants.Count > 0
			&& SkillStatus::BuildingHasAnyOccupantSkill(pBuilding)
			&& SkillStatus::EvaluateBuildingOccupantSkillCanFire(
				pBuilding, pTarget, checkRange) == FireError::BUSY)
		{
			R->EAX(static_cast<DWORD>(FireError::BUSY));
		}
	}
	return 0;
}

DEFINE_HOOK(0x458DB0, BuildingClass_IsWeaponEquipped_OccupantSkill, 0x5)
{
	enum { ReturnAl = 0x458DC2 };
	GET(BuildingClass*, pBuilding, ECX);
	if (pBuilding && pBuilding->Occupants.Count > 0
		&& SkillStatus::BuildingHasAnyOccupantSkill(pBuilding))
	{
		R->AL(1);
		return ReturnAl;
	}
	return 0;
}

DEFINE_HOOK(0x7010D0, TechnoClass_CanPlayerFire_OccupantSkill, 0x9)
{
	enum { ReturnAl = 0x701114 };
	GET(TechnoClass*, pThis, ECX);
	if (BuildingClass* pBuilding = abstract_cast<BuildingClass*>(pThis))
	{
		if (pBuilding->Occupants.Count > 0
			&& !pBuilding->Deactivated
			&& pBuilding->Owner
			&& pBuilding->Owner->IsControlledByCurrentPlayer()
			&& !pBuilding->IsUnderEMP()
			&& SkillStatus::BuildingHasAnyOccupantSkill(pBuilding))
		{
			R->AL(1);
			return ReturnAl;
		}
	}
	return 0;
}

// InfantryClass::Shape_Number (0x518D80, __thiscall, 0 stack args, ret at 0x518F88):
// Override infantry body sequence frame when a custom skill action animation is active.
DEFINE_HOOK(0x518D80, InfantryClass_ShapeNumber_SkillAction, 0x5)
{
	enum { ReturnShapeNumber = 0x518F88 };
	GET(InfantryClass*, pInf, ECX);
	const int custom = SkillApi::TryGetInfantryActionFrame(pInf);
	if (custom >= 0)
	{
		R->EAX(custom);
		return ReturnShapeNumber;
	}
	return 0;
}

// ForcePlaced building idle/active/super animation restoration after construction
DEFINE_HOOK(0x449AC5, BuildingClass_MissionConstruction_BeforeIdle_SkillPlacement, 0x9)
{
	GET(BuildingClass*, pBuilding, ESI);
	TechnoExt* pExt = TechnoExt::TryFetch(pBuilding);
	if (pExt && pExt->ForcePlaced)
	{
		pExt->ForcePlaced = false;
		pBuilding->BState = static_cast<int>(BStateType::None);
		++Unsorted::ScenarioInit;
		pBuilding->BeginMode(BStateType::Idle);
		--Unsorted::ScenarioInit;
		pBuilding->PlayNthAnim(BuildingAnimSlot::Super);
	}
	else
	{
		pBuilding->BeginMode(BStateType::Idle);
	}
	return 0x449ACE;
}

// Veterancy / Repair / Money change reports for SkillUI cost & availability updates
DEFINE_HOOK(0x6FA145, TechnoClass_Update_RankChanged_SkillUI, 0x6)
{
	GET(TechnoClass*, pThis, ESI);
	GET(int, newRank, EAX);
	const int oldRank = static_cast<int>(pThis->CurrentRanking);
	pThis->CurrentRanking = static_cast<Rank>(newRank);
	if (oldRank != static_cast<int>(Rank::Invalid) && oldRank != newRank)
	{
		SkillUiBus::PublishUnitAvailabilityChanged(pThis, SkillAvailabilityChangeReason::Veterancy);
		SkillApi::OnMemberVeterancyChanged(pThis);
	}
	return 0x6FA14B;
}

DEFINE_HOOK(0x6F4D59, TechnoClass_Repair_HealthStore_SkillUI, 0x6)
{
	GET(TechnoClass*, pThis, ESI);
	GET(int, repairStep, EDI);
	const int oldHealth = pThis->Health;
	const int newHealth = oldHealth + repairStep;
	pThis->Health = newHealth;
	pThis->EstimatedHealth += repairStep;
	SkillApi::OnHealthChanged(pThis, oldHealth, newHealth);
	return 0x6F4D5F;
}

DEFINE_HOOK(0x4F995C, HouseClass_GiveMoney_Report_SkillUI, 0x6)
{
	GET(HouseClass*, pThis, ECX);
	GET(int, newBalance, EDX);
	GET_STACK(int, amount, 0x4);
	const int oldBalance = newBalance - amount;
	pThis->Balance = newBalance;
	SkillApi::OnMoneyChanged(pThis, oldBalance, newBalance);
	return 0x4F9962;
}

DEFINE_HOOK(0x4F98BF, HouseClass_TakeMoney_ReportA_SkillUI, 0x6)
{
	GET(HouseClass*, pThis, EBX);
	GET(int, newBalance, EAX);
	const int oldBalance = pThis->Balance;
	pThis->Balance = newBalance;
	SkillApi::OnMoneyChanged(pThis, oldBalance, newBalance);
	return 0x4F98C5;
}

DEFINE_HOOK(0x4F98D5, HouseClass_TakeMoney_ReportB_SkillUI, 0x6)
{
	GET(HouseClass*, pThis, EBX);
	GET(int, newBalance, ECX);
	const int oldBalance = pThis->Balance;
	pThis->Balance = newBalance;
	SkillApi::OnMoneyChanged(pThis, oldBalance, newBalance);
	return 0x4F98DB;
}
