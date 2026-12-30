#include <EventClass.h>
#include <TunnelLocomotionClass.h>
#include <JumpjetLocomotionClass.h>

#include <Ext/Anim/Body.h>
#include <Ext/BuildingType/Body.h>
#include <Ext/Infantry/Body.h>
#include <Ext/Unit/Body.h>

namespace SpawnQueueTemp
{
	struct TypeCount
	{
		AircraftTypeClass* Type;
		int Count;
	};

	static std::vector<TypeCount> Counts;
}

#pragma region SlaveManagerClass

// Issue #601
// Author : TwinkleStar
DEFINE_HOOK(0x6B0C2C, SlaveManagerClass_FreeSlaves_SlavesFreeSound, 0x5)
{
	GET(TechnoClass*, pSlave, EDI);

	const auto pTypeExt = InfantryTypeExt::Fetch(static_cast<InfantryClass*>(pSlave)->Type);
	const int sound = pTypeExt->SlavesFreeSound.Get(RulesClass::Instance->SlavesFreeSound);
	if (sound != -1)
		VocClass::PlayAt(sound, pSlave->Location);

	return 0x6B0C65;
}

DEFINE_HOOK_AGAIN(0x6B0BA4, SlaveManagerClass_Killed_DecideOwner, 0x6)
DEFINE_HOOK(0x6B0B9C, SlaveManagerClass_Killed_DecideOwner, 0x6)
{
	enum { KillTheSlave = 0x6B0BDF, ChangeSlaveOwner = 0x6B0BB4 };

	GET(InfantryClass*, pSlave, ESI);

	const auto pTypeExt = InfantryTypeExt::Fetch(pSlave->Type);

	switch (pTypeExt->Slaved_OwnerWhenMasterKilled.Get())
	{
	case SlaveChangeOwnerType::Suicide:
		return KillTheSlave;

	case SlaveChangeOwnerType::Master:
		R->EAX(pSlave->Owner);
		return ChangeSlaveOwner;

	case SlaveChangeOwnerType::Neutral:
		if (const auto pNeutral = HouseClass::FindNeutral())
		{
			R->EAX(pNeutral);
			return ChangeSlaveOwner;
		}

	default: // SlaveChangeOwnerType::Killer
		break;
	}

	if (R->Origin() == 0x6B0BA4)
	{
		// 0x6B0BA4: master sold / self-destroyed (killer == 0).
		// Replicate the vanilla fallback: give the slave to the neutral house,
		// otherwise destroy it. Avoid `return 0` here so we bypass the vanilla
		// `mov eax,[esp+arg_4]; test eax,eax` sequence and branch explicitly.
		if (const auto pNeutral = HouseClass::FindNeutral())
		{
			R->EAX(pNeutral);
			return ChangeSlaveOwner;
		}
		return KillTheSlave;

	}

	return 0;
}

// Fix slaves cannot always suicide due to armor multiplier or something
DEFINE_PATCH(0x6B0BF7,
	0x6A, 0x01  // push 1       // ignoreDefense=false->true
);

#pragma endregion

#pragma region SpawnManagerClass

DEFINE_HOOK(0x6B7265, SpawnManagerClass_AI_UpdateTimer, 0x6)
{
	GET(SpawnManagerClass* const, pThis, ESI);

	auto const pOwner = pThis->Owner;

	if (pOwner && pThis->Status == SpawnManagerStatus::Launching && pThis->CountDockedSpawns() != 0)
	{
		auto const pTypeExt = TechnoExt::Fetch(pOwner)->TypeExtData;

		if (pTypeExt->Spawner_DelayFrames.isset())
			R->EAX(std::min(pTypeExt->Spawner_DelayFrames.Get(), 10));

	}

	return 0;
}

// Fix Jumpjets can not spawn missiles in air.
DEFINE_HOOK(0x6B72FE, SpawnerManagerClass_AI_MissileCheck, 0x9)
{
	enum { SpawnMissile = 0x6B735C, NoSpawn = 0x6B795A };

	GET(SpawnManagerClass*, pThis, ESI);

	const auto pLoco = ((FootClass*)pThis->Owner)->Locomotor; // Ares has already handled the building case.
	const auto pLocoInterface = pLoco.GetInterfacePtr();

	return (pLocoInterface->Is_Moving_Now()
		|| (!locomotion_cast<JumpjetLocomotionClass*>(pLoco) && pLocoInterface->Is_Moving())) // Jumpjet should only check Is_Moving_Now.
		? NoSpawn : SpawnMissile;
}

DEFINE_HOOK_AGAIN(0x6B73A8, SpawnManagerClass_AI_SpawnTimer, 0x5)
DEFINE_HOOK(0x6B73B9, SpawnManagerClass_AI_SpawnTimer, 0x5)
{
	GET(SpawnManagerClass* const, pThis, ESI);

	if (auto const pOwner = pThis->Owner)
	{
		auto const pTypeExt = TechnoExt::Fetch(pOwner)->TypeExtData;

		if (pTypeExt->Spawner_DelayFrames.isset())
		{
			pThis->SpawnTimer.Start(pTypeExt->Spawner_DelayFrames.Get());
			return 0x6B73C4;
		}
	}

	return 0;
}

DEFINE_HOOK_AGAIN(0x6B769F, SpawnManagerClass_AI_InitDestination, 0x7)
DEFINE_HOOK(0x6B7600, SpawnManagerClass_AI_InitDestination, 0x6)
{
	enum { SkipGameCode1 = 0x6B760E, SkipGameCode2 = 0x6B76DE };

	GET(SpawnManagerClass* const, pThis, ESI);
	GET(AircraftClass* const, pSpawnee, EDI);

	auto const pOwner = pThis->Owner;
	auto const pTypeExt = TechnoExt::Fetch(pOwner)->TypeExtData;

	if (pTypeExt->Spawner_AttackImmediately.Get(RulesExt::Global()->Spawner_AttackImmediately))
	{
		pSpawnee->SetTarget(pThis->Target);
		pSpawnee->QueueMission(Mission::Attack, true);
		pSpawnee->IsReturningFromAttackRun = false;
	}
	else
	{
		auto const mapCoords = pOwner->GetMapCoords();
		auto const pCell = MapClass::Instance.GetCellAt(mapCoords);
		pSpawnee->SetDestination(pCell->GetNeighbourCell(FacingType::North), true);
		pSpawnee->QueueMission(Mission::Move, false);
	}

	return R->Origin() == 0x6B7600 ? SkipGameCode1 : SkipGameCode2;
}

DEFINE_HOOK(0x6B6D44, SpawnManagerClass_Init_Spawns, 0x5)
{
	enum { Jump = 0x6B6DF0, Change = 0x6B6D53, Continue = 0 };
	GET(SpawnManagerClass*, pThis, ESI);
	GET_STACK(const size_t, i, STACK_OFFSET(0x1C, 0x4));

	auto const pTypeExt = TechnoTypeExt::Fetch(pThis->Owner->GetTechnoType());

	if ((int) i >= pTypeExt->InitialSpawnsNumber.Get(pThis->SpawnCount))
	{
		GET(SpawnControl*, pControl, EBP);
		pControl->Unit = nullptr;
		pControl->SpawnTimer.Start(pThis->RegenRate);
		pControl->Status = SpawnNodeStatus::Dead;
		pThis->SpawnedNodes.AddItem(pControl);
		return Jump;
	}

	if (pTypeExt->Spawns_Queue.size() <= i || !pTypeExt->Spawns_Queue[i])
		return Continue;

	R->EAX(pTypeExt->Spawns_Queue[i]->CreateObject(pThis->Owner->Owner));
	return Change;
}

DEFINE_HOOK(0x6B78D3, SpawnManagerClass_Update_Spawns, 0x6)
{
	GET(SpawnManagerClass*, pThis, ESI);

	auto const pOwner = pThis->Owner;
	auto const pTypeExt = TechnoExt::Fetch(pOwner)->TypeExtData;

	if (pTypeExt->Spawns_Queue.empty())
		return 0;

	auto& counts = SpawnQueueTemp::Counts;
	counts.clear();
	counts.reserve(static_cast<size_t>(pThis->SpawnedNodes.Count));

	for (auto const pNode : pThis->SpawnedNodes)
	{
		if (!pNode->Unit)
			continue;

		auto const pType = pNode->Unit->Type;
		auto const it = std::find_if(counts.begin(), counts.end(), [pType](SpawnQueueTemp::TypeCount const& item) { return item.Type == pType; });

		if (it != counts.end())
			++it->Count;
		else
			counts.push_back({ pType, 1 });
	}

	for (auto const pType : pTypeExt->Spawns_Queue)
	{
		if (!pType)
		{
			auto const nullIt = std::find_if(counts.begin(), counts.end(), [](SpawnQueueTemp::TypeCount const& item) { return !item.Type; });

			if (nullIt != counts.end() && nullIt->Count > 0)
			{
				--nullIt->Count;
				continue;
			}

			return 0;
		}

		auto const it = std::find_if(counts.begin(), counts.end(), [pType](SpawnQueueTemp::TypeCount const& item) { return item.Type == pType; });

		if (it != counts.end() && it->Count > 0)
		{
			--it->Count;
			continue;
		}

		R->EAX(pType->CreateObject(pOwner->Owner));
		return 0x6B78EA;
	}

	return 0;
}

DEFINE_HOOK(0x6B7282, SpawnManagerClass_AI_PromoteSpawns, 0x5)
{
	GET(SpawnManagerClass*, pThis, ESI);

	auto const pTypeExt = TechnoExt::Fetch(pThis->Owner)->TypeExtData;

	if (pTypeExt->Promote_IncludeSpawns.Get(RulesExt::Global()->Promote_IncludeSpawns))
	{
		for (auto const pNode : pThis->SpawnedNodes)
		{
			if (auto const pUnit = pNode->Unit)
			{
				const float unitVeterancy = pUnit->Veterancy.Veterancy;
				const float ownerVeterancy = pThis->Owner->Veterancy.Veterancy;

				if (unitVeterancy < ownerVeterancy)
					pUnit->Veterancy.Add(ownerVeterancy - unitVeterancy);
			}
		}
	}

	return 0;
}

DEFINE_HOOK(0x6B77B4, SpawnManagerClass_Update_RecycleSpawned, 0x7)
{
	enum { Recycle = 0x6B77FF, NoRecycle = 0x6B7838 };

	GET(SpawnManagerClass* const, pThis, ESI);
	GET(AircraftClass* const, pSpawner, EDI);
	GET(CellStruct* const, pCarrierMapCrd, EBP);

	auto const pCarrier = pThis->Owner;
	auto const pCarrierTypeExt = TechnoExt::Fetch(pCarrier)->TypeExtData;
	auto const spawnerCrd = pSpawner->GetCoords();

	auto shouldRecycleSpawned = [&]()
	{
		auto const& FLH = pCarrierTypeExt->Spawner_RecycleCoord;
		auto const recycleCrd = FLH != CoordStruct::Empty
			? TechnoExt::GetFLHAbsoluteCoords(pCarrier, FLH, pCarrierTypeExt->Spawner_RecycleOnTurret.Get(RulesExt::Global()->Spawner_RecycleOnTurret))
			: pCarrier->GetCoords();
		auto const deltaCrd = spawnerCrd - recycleCrd;
		const int recycleRange = pCarrierTypeExt->Spawner_RecycleRange.Get(RulesExt::Global()->Spawner_RecycleRange);

		if (recycleRange < 0)
		{
			// This is a fix to vanilla behavior. Buildings bigger than 1x1 will recycle the spawner correctly.
			// 182 is √2/2 * 256. 20 is same to vanilla behavior.
			return (pCarrier->WhatAmI() == AbstractType::Building)
				? (deltaCrd.X <= 182 && deltaCrd.Y <= 182 && deltaCrd.Z < 20)
				: (pSpawner->GetMapCoords() == *pCarrierMapCrd && deltaCrd.Z < 20);
		}

		return deltaCrd.Magnitude() <= recycleRange;
	};

	if (shouldRecycleSpawned())
	{
		AnimExt::CreateRandomAnim(pCarrierTypeExt->Spawner_RecycleAnim, spawnerCrd, pSpawner, pSpawner->Owner, true);
		pSpawner->SetLocation(pCarrier->GetCoords());
		return Recycle;
	}

	return NoRecycle;
}

// Change destination to RecycleFLH.
DEFINE_HOOK(0x4D962B, FootClass_SetDestination_RecycleFLH, 0x5)
{
	GET(FootClass* const, pThis, EBP);

	auto const pCarrier = pThis->SpawnOwner;
	auto const pDest = pThis->Destination;

	if (pCarrier && pCarrier == pDest) // This is a spawner returning to its carrier.
	{
		auto const pCarrierTypeExt = TechnoExt::Fetch(pCarrier)->TypeExtData;
		auto const& FLH = pCarrierTypeExt->Spawner_RecycleCoord;

		if (FLH != CoordStruct::Empty)
		{
			GET(CoordStruct*, pDestCrd, EAX);
			*pDestCrd += TechnoExt::GetFLHAbsoluteCoords(pCarrier, FLH, pCarrierTypeExt->Spawner_RecycleOnTurret.Get(RulesExt::Global()->Spawner_RecycleOnTurret)) - pCarrier->GetCoords();
		}
	}
	else if (!pThis->GetTechnoType()->MissileSpawn && pDest->WhatAmI() == AbstractType::Building
		&& pThis->SendCommand(RadioCommand::QueryCanEnter, static_cast<BuildingClass*>(pDest)) != RadioCommand::AnswerPositive)
	{
		GET(CoordStruct*, pDestCrd, EAX);
		auto crd = pDest->GetCoords();
		crd.X = ((crd.X >> 8) << 8) + 128;
		crd.Y = ((crd.Y >> 8) << 8) + 128;
		*pDestCrd = crd;
	}

	return 0;
}

DEFINE_HOOK(0x6B74F0, SpawnManagerClass_AI_UseTurretFacing, 0x5)
{
	GET(SpawnManagerClass* const, pThis, ESI);

	auto const pTechno = pThis->Owner;

	if (pTechno->HasTurret() && TechnoExt::Fetch(pTechno)->TypeExtData->Spawner_UseTurretFacing.Get(RulesExt::Global()->Spawner_UseTurretFacing))
		R->EAX(pTechno->SecondaryFacing.Current().Raw);

	return 0;
}

DEFINE_HOOK(0x418CF3, AircraftClass_Mission_Attack_ReturnToSpawnOwner, 0x5)
{
	enum { SkipGameCode = 0x418D00 };

	GET(AircraftClass* const, pThis, ESI);

	const auto pSpawnOwner = pThis->SpawnOwner;

	if (!pSpawnOwner)
		return 0;

	pThis->SetDestination(pSpawnOwner, true);
	pThis->QueueMission(Mission::Move, false);

	return SkipGameCode;
}

#pragma endregion

#pragma region WakeAnims

DEFINE_HOOK_AGAIN(0x69FEDC, Locomotion_Process_Wake, 0x6)  // Ship
DEFINE_HOOK_AGAIN(0x4B0814, Locomotion_Process_Wake, 0x6)  // Drive
DEFINE_HOOK(0x514AB4, Locomotion_Process_Wake, 0x6)  // Hover
{
	GET(ILocomotion* const, iloco, ESI);
	__assume(iloco != nullptr);
	const auto pTypeExt = TechnoExt::Fetch(static_cast<LocomotionClass*>(iloco)->LinkedTo)->TypeExtData;
	R->EDX(pTypeExt->Wake.Get(RulesClass::Instance->Wake));

	return R->Origin() + 0xC;
}

DEFINE_HOOK(0x4B079D, DriveLocomotionClass_Process_MakesWake, 0x5)
{
	enum { NoWake = 0x4B0828 };
	GET(ILocomotion* const, pThis, ESI);
	const auto pLinkedTo = static_cast<LocomotionClass*>(pThis)->LinkedTo;
	return TechnoExt::Fetch(pLinkedTo)->TypeExtData->MakesWake.Get(RulesExt::Global()->DriveLocomotorMakesWake) ? 0 : NoWake;
}

DEFINE_HOOK(0x514A32, HoverLocomotionClass_Process_MakesWake, 0x5)
{
	enum { NoWake = 0x514AC8 };
	GET(ILocomotion* const, pThis, ESI);
	const auto pLinkedTo = static_cast<LocomotionClass*>(pThis)->LinkedTo;
	return TechnoExt::Fetch(pLinkedTo)->TypeExtData->MakesWake.Get(RulesExt::Global()->HoverLocomotorMakesWake) ? 0 : NoWake;
}

DEFINE_HOOK(0x69FE4A, ShipLocomotionClass_Process_MakesWake, 0x6)
{
	enum { NoWake = 0x69FEF0 };
	GET(ILocomotion* const, pThis, ESI);
	const auto pLinkedTo = static_cast<LocomotionClass*>(pThis)->LinkedTo;
	return TechnoExt::Fetch(pLinkedTo)->TypeExtData->MakesWake.Get(RulesExt::Global()->ShipLocomotorMakesWake) ? 0 : NoWake;
}

namespace GrappleUpdateTemp
{
	TechnoClass* pThis;
}

DEFINE_HOOK(0x629E9B, ParasiteClass_GrappleUpdate_MakeWake_SetContext, 0x5)
{
	GET(TechnoClass*, pThis, ECX);
	GrappleUpdateTemp::pThis = pThis;

	return 0;
}

DEFINE_HOOK(0x629FA3, ParasiteClass_GrappleUpdate_MakeWake, 0x6)
{
	const auto pTypeExt = TechnoExt::Fetch(GrappleUpdateTemp::pThis)->TypeExtData;
	R->EDX(pTypeExt->Wake_Grapple.Get(RulesExt::Global()->Wake_Grapple.Get(pTypeExt->Wake.Get(RulesClass::Instance->Wake))));

	return 0x629FA9;
}

DEFINE_HOOK(0x7365AD, UnitClass_Update_SinkingWake, 0x6)
{
	GET(UnitClass* const, pThis, ESI);

	const auto pTypeExt = TechnoTypeExt::Fetch(pThis->Type);
	R->ECX(pTypeExt->Wake_Sinking.Get(RulesExt::Global()->Wake_Sinking.Get(pTypeExt->Wake.Get(RulesClass::Instance->Wake))));

	return 0x7365B3;
}

DEFINE_HOOK(0x737F05, UnitClass_ReceiveDamage_SinkingWake, 0x6)
{
	GET(UnitClass* const, pThis, ESI);

	const auto pTypeExt = TechnoTypeExt::Fetch(pThis->Type);
	R->ECX(pTypeExt->Wake_Sinking.Get(RulesExt::Global()->Wake_Sinking.Get(pTypeExt->Wake.Get(RulesClass::Instance->Wake))));

	return 0x737F0B;
}

DEFINE_HOOK(0x75AC93, WalkLocomotionClass_Process_Wake, 0x6)
{
	GET(ILocomotion* const, pThis, ESI);
	const auto pLinkedTo = static_cast<LocomotionClass*>(pThis)->LinkedTo;

	if (!TechnoExt::Fetch(pLinkedTo)->TypeExtData->MakesWake.Get(RulesExt::Global()->WalkLocomotorMakesWake))
		return 0;

	if (pThis->Is_Really_Moving_Now() && !(Unsorted::CurrentFrame % 10) && !pLinkedTo->OnBridge && pLinkedTo->GetCell()->LandType == LandType::Water)
	{
		const auto pAnimType = TechnoExt::Fetch(pLinkedTo)->TypeExtData->Wake.Get(RulesClass::Instance->Wake);
		auto location = pLinkedTo->GetCoords();
		GameCreate<AnimClass>(pAnimType, location, 0, 1, 0x600u, false);
	}

	return 0;
}

#pragma endregion

#pragma region TunnelLocomotionClass

DEFINE_HOOK(0x728F74, TunnelLocomotionClass_Process_KillAnims, 0x5)
{
	GET(ILocomotion*, pThis, ESI);

	const auto pLoco = static_cast<TunnelLocomotionClass*>(pThis);
	const auto pExt = FootExt::Fetch(pLoco->LinkedTo);
	pExt->IsBurrowed = true;

	if (const auto pShieldData = pExt->Shield.get())
		pShieldData->SetAnimationVisibility(false);

	for (auto const& attachEffect : pExt->AttachedEffects)
	{
		attachEffect->SetAnimationTunnelState(false);
	}

	return 0;
}

DEFINE_HOOK(0x728E5F, TunnelLocomotionClass_Process_RestoreAnims, 0x7)
{
	GET(ILocomotion*, pThis, ESI);

	const auto pLoco = static_cast<TunnelLocomotionClass*>(pThis);

	if (pLoco->State == TunnelLocomotionClass::State::PreDigOut)
	{
		const auto pExt = FootExt::Fetch(pLoco->LinkedTo);
		pExt->IsBurrowed = false;

		if (const auto pShieldData = pExt->Shield.get())
			pShieldData->SetAnimationVisibility(true);

		for (auto const& attachEffect : pExt->AttachedEffects)
		{
			attachEffect->SetAnimationTunnelState(true);
		}
	}

	return 0;
}

DEFINE_HOOK(0x728F89, TunnelLocomotionClass_Process_SubterraneanHeight1, 0x5)
{
	enum { Skip = 0x728FA6, Continue = 0x728F90 };

	GET(TechnoClass*, pLinkedTo, ECX);
	GET(const int, height, EAX);

	auto const pTypeExt = TechnoExt::Fetch(pLinkedTo)->TypeExtData;

	if (height == pTypeExt->SubterraneanHeight.Get(RulesExt::Global()->SubterraneanHeight))
		return Continue;

	return Skip;
}

DEFINE_HOOK(0x728FC6, TunnelLocomotionClass_Process_SubterraneanHeight2, 0x5)
{
	enum { Skip = 0x728FCD, Continue = 0x729021 };

	GET(TechnoClass*, pLinkedTo, ECX);
	GET(const int, height, EAX);

	auto const pTypeExt = TechnoExt::Fetch(pLinkedTo)->TypeExtData;

	if (height <= pTypeExt->SubterraneanHeight.Get(RulesExt::Global()->SubterraneanHeight))
		return Continue;

	return Skip;
}

DEFINE_HOOK(0x728FF2, TunnelLocomotionClass_Process_SubterraneanHeight3, 0x6)
{
	enum { SkipGameCode = 0x72900C };

	GET(ILocomotion*, pThis, ESI);
	GET(const int, heightOffset, EAX);
	REF_STACK(int, height, 0x14);

	auto const pLinkedTo = static_cast<TunnelLocomotionClass*>(pThis)->LinkedTo;
	auto const pTypeExt = TechnoExt::Fetch(pLinkedTo)->TypeExtData;
	const int subtHeight = pTypeExt->SubterraneanHeight.Get(RulesExt::Global()->SubterraneanHeight);
	height -= heightOffset;

	if (height < subtHeight)
		height = subtHeight;

	return SkipGameCode;
}

DEFINE_HOOK(0x7295E2, TunnelLocomotionClass_ProcessStateDigging_SubterraneanHeight, 0xC)
{
	enum { SkipGameCode = 0x7295EE };

	GET(TechnoClass*, pLinkedTo, EAX);
	REF_STACK(int, height, STACK_OFFSET(0x44, -0x8));

	auto const pTypeExt = TechnoExt::Fetch(pLinkedTo)->TypeExtData;
	height = pTypeExt->SubterraneanHeight.Get(RulesExt::Global()->SubterraneanHeight);

	return SkipGameCode;
}

#pragma endregion

#pragma region Disguise

DEFINE_HOOK(0x522790, InfantryClass_ClearDisguise_DefaultDisguise, 0x6)
{
	GET(InfantryClass*, pThis, ECX);
	auto const pExt = InfantryTypeExt::Fetch(pThis->Type);

	if (pExt->DefaultDisguise)
	{
		pThis->Disguise = pExt->DefaultDisguise;
		pThis->DisguisedAsHouse = pThis->Owner;
		pThis->Disguised = true;
		return 0x5227BF;
	}

	pThis->Disguised = false;

	return 0;
}

DEFINE_HOOK(0x746A30, UnitClass_UpdateDisguise_DefaultMirageDisguises, 0x5)
{
	enum { Apply = 0x746A6C };

	GET(UnitClass*, pThis, ESI);
	const auto& disguises = UnitTypeExt::Fetch(pThis->Type)->DefaultMirageDisguises.GetElements(RulesClass::Instance->DefaultMirageDisguises);
	TerrainTypeClass* pDisguiseAs = nullptr;

	if (const int size = static_cast<int>(disguises.size()))
		pDisguiseAs = disguises[ScenarioClass::Instance->Random.RandomRanged(0, size - 1)];

	R->EAX(pDisguiseAs);
	return Apply;
}

DEFINE_HOOK(0x74691D, UnitClass_UpdateDisguise_EMP, 0x6)
{
	GET(UnitClass*, pThis, ESI);
	// Remove mirage disguise if under emp or being flipped, approximately 15 deg
	// Deactivated mirage should still be able to keep disguise
	if (pThis->IsUnderEMP() || std::abs(pThis->AngleRotatedForwards) > 0.25f || std::abs(pThis->AngleRotatedSideways) > 0.25f)
	{
		pThis->ClearDisguise();
		R->EAX(pThis->MindControlRingAnim);
		return 0x746AA5;
	}

	return 0x746931;
}

#pragma endregion

#pragma region AttackMindControlledDelay

static bool __fastcall CanAttackMindControlled(TechnoClass* pControlled, TechnoClass* pRetaliator)
{
	const auto pMind = pControlled->MindControlledBy;

	if (!pMind || pRetaliator->Berzerk)
		return true;

	const auto pManager = pMind->CaptureManager;

	if (!pManager || !pRetaliator->Owner->IsAlliedWith(pManager->GetOriginalOwner(pControlled)))
		return true;

	return TechnoExt::Fetch(pControlled)->BeControlledThreatFrame <= Unsorted::CurrentFrame;
}

DEFINE_HOOK(0x7089E8, TechnoClass_AllowedToRetaliate_AttackMindControlledDelay, 0x6)
{
	enum { CannotRetaliate = 0x708B17 };

	GET(TechnoClass* const, pThis, ESI);
	GET(TechnoClass* const, pAttacker, EBP);

	return CanAttackMindControlled(pAttacker, pThis) ? 0 : CannotRetaliate;
}

DEFINE_HOOK(0x6F88BF, TechnoClass_CanAutoTargetObject_AttackMindControlledDelay, 0x6)
{
	enum { CannotSelect = 0x6F894F };

	GET(ObjectClass* const, pTarget, ESI);

	if (const auto pTechno = abstract_cast<TechnoClass*>(pTarget))
	{
		GET(TechnoClass* const, pThis, EDI);

		if (!CanAttackMindControlled(pTechno, pThis))
			return CannotSelect;
	}

	return 0;
}

#pragma endregion

#pragma region ExtendedGattlingRateDown

DEFINE_HOOK(0x70DE40, TechnoClass_GattlingValueRateDown_GattlingRateDownDelay, 0xA)
{
	enum { Return = 0x70DE62 };

	GET(BuildingClass* const, pThis, ECX);

	const auto pExt = TechnoExt::Fetch(pThis);
	const auto pTypeExt = pExt->TypeExtData;

	if (pTypeExt->RateDown_Delay < 0)
		return Return;

	++pExt->AccumulatedGattlingValue;
	int remain = pExt->AccumulatedGattlingValue;

	if (!pExt->ShouldUpdateGattlingValue)
		remain -= pTypeExt->RateDown_Delay;

	if (remain <= 0)
		return Return;

	// Time's up
	GET_STACK(int, rateDown, STACK_OFFSET(0x0, 0x4));
	pExt->AccumulatedGattlingValue = 0;
	pExt->ShouldUpdateGattlingValue = true;

	if (pThis->Ammo <= pTypeExt->RateDown_Cover_AmmoBelow)
		rateDown = pTypeExt->RateDown_Cover_Value;

	if (!rateDown)
	{
		pThis->GattlingValue = 0;
		return Return;
	}

	const int newValue = pThis->GattlingValue - (rateDown * remain);
	pThis->GattlingValue = (newValue <= 0) ? 0 : newValue;
	return Return;
}

DEFINE_HOOK(0x70DE70, TechnoClass_GattlingRateUp_GattlingRateDownReset, 0x5)
{
	GET(TechnoClass* const, pThis, ECX);

	const auto pExt = TechnoExt::Fetch(pThis);
	pExt->AccumulatedGattlingValue = 0;
	pExt->ShouldUpdateGattlingValue = false;

	return 0;
}

DEFINE_HOOK(0x70E01E, TechnoClass_GattlingRateDown_GattlingRateDownDelay, 0x6)
{
	enum { SkipGameCode = 0x70E04D };

	GET(TechnoClass* const, pThis, ESI);

	const auto pExt = TechnoExt::Fetch(pThis);
	const auto pTypeExt = pExt->TypeExtData;

	if (pTypeExt->RateDown_Delay < 0)
		return SkipGameCode;

	GET_STACK(const int, rateMult, STACK_OFFSET(0x10, 0x4));

	pExt->AccumulatedGattlingValue += rateMult;
	int remain = pExt->AccumulatedGattlingValue;

	if (!pExt->ShouldUpdateGattlingValue)
		remain -= pTypeExt->RateDown_Delay;

	if (remain <= 0 && rateMult)
		return SkipGameCode;

	// Time's up
	pExt->AccumulatedGattlingValue = 0;
	pExt->ShouldUpdateGattlingValue = true;

	if (!rateMult)
	{
		pThis->GattlingValue = 0;
		return SkipGameCode;
	}

	const auto rateDown = (pThis->Ammo <= pTypeExt->RateDown_Cover_AmmoBelow) ? pTypeExt->RateDown_Cover_Value.Get() : pTypeExt->OwnerObject()->RateDown;

	if (!rateDown)
	{
		pThis->GattlingValue = 0;
		return SkipGameCode;
	}

	const int newValue = pThis->GattlingValue - (rateDown * remain);
	pThis->GattlingValue = (newValue <= 0) ? 0 : newValue;
	return SkipGameCode;
}

#pragma endregion

#pragma region NoTurretUnitAlwaysTurnToTarget

DEFINE_HOOK(0x7410BB, UnitClass_GetFireError_CheckFacingError, 0x8)
{
	enum { NoNeedToCheck = 0x74132B, ContinueCheck = 0x7410C3 };

	GET(const FireError, fireError, EAX);

	if (fireError == FireError::OK)
		return ContinueCheck;

	GET(UnitClass* const, pThis, ESI);

	const auto pType = pThis->Type;

	if (!UnitTypeExt::Fetch(pType)->NoTurret_TrackTarget.Get(RulesExt::Global()->NoTurret_TrackTarget))
		return NoNeedToCheck;

	return (fireError == FireError::REARM && !pType->Turret && !pThis->IsWarpingIn()) ? ContinueCheck : NoNeedToCheck;
}

#pragma endregion

#pragma region Misc

// I must not regroup my forces.
DEFINE_HOOK(0x739920, UnitClass_TryToDeploy_DisableRegroupAtNewConYard, 0x6)
{
	enum { SkipRegroup = 0x73992B, DoNotSkipRegroup = 0 };

	return RulesExt::Global()->GatherWhenMCVDeploy ? DoNotSkipRegroup : SkipRegroup;
}

DEFINE_HOOK(0x736234, UnitClass_ChronoSparkleDelay, 0x5)
{
	R->ECX(RulesExt::Global()->ChronoSparkleDisplayDelay);
	return 0x736239;
}

DEFINE_HOOK(0x51BAFB, InfantryClass_ChronoSparkleDelay, 0x5)
{
	R->ECX(RulesExt::Global()->ChronoSparkleDisplayDelay);
	return 0x51BB00;
}

DEFINE_HOOK_AGAIN(0x5F4718, ObjectClass_Select, 0x7)
DEFINE_HOOK(0x5F46AE, ObjectClass_Select, 0x7)
{
	GET(ObjectClass*, pThis, ESI);

	pThis->IsSelected = true;

	if (RulesExt::Global()->SetTabBySelectingFactory && pThis->WhatAmI() == AbstractType::Building && pThis->GetOwningHouse()->IsCurrentPlayer())
	{
		auto const pBldTypeExt = BuildingTypeExt::Fetch(specific_cast<BuildingClass*>(pThis)->Type);
		const int tabIndex = pBldTypeExt->SetTabBySelecting;

		if (tabIndex >= 0 && tabIndex < 4)
		{
			TabClass::Instance.SetTab(tabIndex);
		}
		else if (tabIndex < 0)
		{
			switch (specific_cast<BuildingClass*>(pThis)->Type->Factory)
			{
			case AbstractType::InfantryType:
				TabClass::Instance.SetTab(2);
				break;
			case AbstractType::UnitType:
			case AbstractType::AircraftType:
				TabClass::Instance.SetTab(3);
				break;
			case AbstractType::BuildingType:
				TabClass::Instance.SetTab(SidebarClass::Instance.ActiveTabIndex == 0 ? 1 : 0); // A controversial design, but no one has yet proposed a better one.
				break;
			default:
				break;
			}
		}
	}

	if (!Phobos::Config::ShowFlashOnSelecting)
		return 0;

	auto const duration = RulesExt::Global()->SelectionFlashDuration;

	if (duration > 0 && pThis->GetOwningHouse()->IsControlledByCurrentPlayer())
		pThis->Flash(duration);

	return 0;
}

DEFINE_HOOK(0x51B20E, InfantryClass_AssignTarget_FireOnce, 0x6)
{
	enum { SkipGameCode = 0x51B255 };

	GET(InfantryClass*, pThis, ESI);
	GET(AbstractClass*, pTarget, EBX);

	if (!pTarget)
	{
		auto const pExt = InfantryExt::Fetch(pThis);

		if (pExt->SkipTargetChangeResetSequence)
		{
			pThis->IsFiring = false;
			pExt->SkipTargetChangeResetSequence = false;
			return SkipGameCode;
		}
	}

	return 0;
}

// Update attached anim layers after parent unit changes layer.
static void __fastcall DisplayClass_Submit_Wrapper(DisplayClass* pThis, void* _, ObjectClass* pObject)
{
	pThis->Submit(pObject);

	if (auto const pTechno = abstract_cast<TechnoClass*>(pObject))
		TechnoExt::UpdateAttachedAnimLayers(pTechno);
}

DEFINE_FUNCTION_JUMP(CALL, 0x54B18E, DisplayClass_Submit_Wrapper);  // JumpjetLocomotionClass_Process
DEFINE_FUNCTION_JUMP(CALL, 0x4CD4E7, DisplayClass_Submit_Wrapper);  // FlyLocomotionClass_Update

// Oct 26, 2024 - Starkku: Fixes SecondaryFire / SecondaryProne sequences not remapping to WetAttack in water.
// Ideally there would be WetAttackSecondary but adding new sequences would be a big undertaking.
// Also adds a toggle for not using water sequences at all
DEFINE_HOOK(0x51D7E0, InfantryClass_DoAction_Water, 0x5)
{
	enum { Continue= 0x51D7EC, SkipWaterSequences = 0x51D842, UseSwim = 0x51D83D, UseWetAttack = 0x51D82F };

	GET(InfantryClass*, pThis, ESI);
	GET(const Sequence, sequence, EDI);

	R->EBP(0); // Restore overridden instructions.

	const auto pTypeExt = InfantryTypeExt::Fetch(pThis->Type);
	if (pTypeExt->OnlyUseLandSequences.Get(RulesExt::Global()->OnlyUseLandSequences))
		return SkipWaterSequences;

	if (sequence == Sequence::Walk || sequence == Sequence::Crawl) // Restore overridden instructions.
		return UseSwim;
	else if ((sequence == Sequence::SecondaryFire || sequence == Sequence::SecondaryProne) && pTypeExt->SecondaryFireSequenceLandOnly.Get(RulesExt::Global()->SecondaryFireSequenceLandOnly))
		return UseWetAttack;

	return Continue;
}

static bool __fastcall LocomotorCheckForBunkerable(TechnoTypeClass* pType)
{
	auto const loco = pType->Locomotor;

	// Other locomotors will either cause the game to crash or fail to enter the tank bunker properly.
	return loco == LocomotionClass::CLSIDs::Drive
		|| loco == LocomotionClass::CLSIDs::Walk
		|| loco == LocomotionClass::CLSIDs::Tunnel
		|| loco == LocomotionClass::CLSIDs::Teleport
		|| loco == LocomotionClass::CLSIDs::Jumpjet;
}

DEFINE_HOOK(0x70FB73, FootClass_IsBunkerableNow_Dehardcode, 0x6)
{
	enum { CanEnter = 0x70FBAF, NoEnter = 0x70FB7D };

	GET(FootClass*, pThis, ESI);

	if (pThis->ParasiteEatingMe)
		return NoEnter;

	GET(TechnoTypeClass*, pType, EAX);

	if (!LocomotorCheckForBunkerable(pType))
		return NoEnter;

	auto const pTypeExt = TechnoTypeExt::Fetch(pType);
	return pTypeExt->BunkerableAnyway ? CanEnter : 0;
}

// Update it only once per frame, should be enough for the command
namespace DeployPriorityTemp
{
	int Frame;
	int DeployPriority;
	std::vector<TechnoTypeClass*> SelectType;
}

DEFINE_HOOK(0x730D0F, ProcessDeployCommand_DeployFilter, 0x6)
{
	enum { SkipDeploy = 0x730D24 };

	GET_STACK(const int, selectedObjectCount, STACK_OFFSET(0x18, -0x4));

	if (selectedObjectCount > 1)
	{
		if (DeployPriorityTemp::Frame != Unsorted::CurrentFrame)
		{
			DeployPriorityTemp::Frame = Unsorted::CurrentFrame;
			DeployPriorityTemp::DeployPriority = -1;
			DeployPriorityTemp::SelectType.clear();

			for (const auto pObject : ObjectClass::CurrentObjects)
			{
				if ((pObject->AbstractFlags & AbstractFlags::Techno) != AbstractFlags::None)
				{
					const auto pObjTypeExt = TechnoExt::Fetch(static_cast<TechnoClass*>(pObject))->TypeExtData;
					const auto pObjType = pObjTypeExt->OwnerObject();

					if (std::ranges::find(DeployPriorityTemp::SelectType, pObjType) == DeployPriorityTemp::SelectType.cend())
						DeployPriorityTemp::SelectType.push_back(pObjType);

					if (pObjTypeExt->HighDeployPriority)
						DeployPriorityTemp::DeployPriority = 1;
					else if (DeployPriorityTemp::DeployPriority < 0 && !pObjTypeExt->LowDeployPriority)
						DeployPriorityTemp::DeployPriority = 0;
				}
			}
		}

		GET(TechnoClass* const, pTechno, ESI);
		const auto pTypeExt = TechnoExt::Fetch(pTechno)->TypeExtData;

		for (const auto pForbidType : pTypeExt->DeployForbidTypes)
		{
			if (std::ranges::find(DeployPriorityTemp::SelectType, pForbidType) != DeployPriorityTemp::SelectType.cend())
				return SkipDeploy;
		}

		if (Phobos::Config::PriorityDeployFiltering)
		{
			if (DeployPriorityTemp::DeployPriority > 0 && !pTypeExt->HighDeployPriority)
				return SkipDeploy;

			if (pTypeExt->LowDeployPriority && DeployPriorityTemp::DeployPriority >= 0)
				return SkipDeploy;
		}
	}

	return 0;
}

DEFINE_HOOK(0x730D1F, ProcessDeployCommand_VoiceDeploy, 0x5)
{
	GET_STACK(const int, selectedObjectCount, STACK_OFFSET(0x18, -0x4));

	if (selectedObjectCount != 1)
		return 0;

	GET(TechnoClass* const, pTechno, ESI);

	pTechno->VoiceDeploy();

	return 0;
}

// rotation when crashing made optional
DEFINE_HOOK(0x4DECBB, FootClass_Crash_Spin, 0x5)
{
	enum { SkipGameCode = 0x4DED4B };

	GET(FootClass*, pThis, ESI);
	const auto pTypeExt = TechnoExt::Fetch(pThis)->TypeExtData;
	const float multiplier = pTypeExt->CrashSpin_Multiplier;

	if (multiplier > 0.0f)
	{
		auto& random = ScenarioClass::Instance->Random;
		pThis->RockingSidewaysPerFrame = static_cast<float>((random(0, 2147483646) * 4.656612877414201e-10 * 0.15 + 0.1) * multiplier);

		if (!random(0, 1))
			pThis->RockingSidewaysPerFrame *= -1.0f;

		pThis->RockingForwardsPerFrame = static_cast<float>(random(0, 2147483646) * 4.656612877414201e-10 * 0.1 * multiplier);
	}

	return SkipGameCode;
}

// Override the final action to `Sell` for technos with `Unsellable.Direct` set,
// so the sell cursor can be shown over them even when they are not docked and even when
// Ares is loaded (Ares's own hook at 0x6929FC would otherwise set NoSell for infantry).
DEFINE_HOOK(0x692B28, DisplayClass_ChooseAction_AllowCursor, 0x6)
{
	enum { Continue = 0 };

	if (!DisplayClass::Instance.SellMode)
		return Continue;

	GET(ObjectClass*, pObject, ESI);

	if (auto const pTechno = abstract_cast<TechnoClass*>(pObject))
	{
		if (pTechno->Owner != HouseClass::CurrentPlayer)
			return Continue;

		auto const pType = pTechno->GetTechnoType();
		auto const pTypeExt = TechnoTypeExt::Fetch(pType);
		if (pTypeExt->Unsellable_Direct.Get(false))
			R->Stack(0x10, static_cast<int>(Action::Sell));
	}

	return Continue;
}

#pragma endregion

#pragma region Events

DEFINE_HOOK(0x4C7512, EventClass_Execute_StopCommand, 0x6)
{
	GET(TechnoClass* const, pThis, ESI);

	if ((pThis->AbstractFlags & AbstractFlags::Foot) != AbstractFlags::None)
	{
		auto const pExt = FootExt::Fetch(static_cast<FootClass*>(pThis));

		if (pExt->IsTempImmobilized)
		{
			pExt->ImmobilizedSuspendedTarget = nullptr;
			pExt->ImmobilizedSuspendedDestination = nullptr;
		}
	}

	if (auto const pUnit = abstract_cast<UnitClass*, true>(pThis))
	{
		auto const pType = pUnit->Type;

		// issue #112 Make FireOnce=yes work on other TechnoType
		// Author: Starkku
		if (pUnit->CurrentMission == Mission::Unload && pType->DeployFire && !pType->IsSimpleDeployer)
		{
			pUnit->SetTarget(nullptr);
			pThis->QueueMission(Mission::Guard, true);
		}

		// Explicit stop command should reset subterranean harvester state machine.
		auto const pExt = UnitExt::Fetch(pUnit);
		pExt->SubterraneanHarvStatus = 0;
		pExt->SubterraneanHarvRallyPoint = nullptr;
	}
	else if (auto const pBuilding = abstract_cast<BuildingClass*, true>(pThis))
	{
		auto const pType = pBuilding->Type;

		if (pBuilding->CurrentMission == Mission::Unload
			&& pType->DeployFire && pType->Factory == AbstractType::None)
		{
			pBuilding->SetTarget(nullptr);
			pBuilding->ForceMission(Mission::Guard);
		}
	}

	return 0;
}

DEFINE_HOOK(0x4C7462, EventClass_Execute_MegaMission_MoveCommand, 0x5)
{
	enum { SkipGameCode = 0x4C74C0 };

	GET(TechnoClass*, pTechno, EDI);

	if (pTechno->WhatAmI() != AbstractType::Unit)
		return 0;

	GET(EventClass*, pThis, ESI);
	auto const mission = static_cast<Mission>(pThis->MegaMission.Mission);
	auto const pExt = UnitExt::Fetch(static_cast<UnitClass*>(pTechno));

	if (mission == Mission::Move)
	{
		// Explicitly reset subterranean harvester state machine.
		pExt->SubterraneanHarvStatus = 0;
		pExt->SubterraneanHarvRallyPoint = nullptr;

		// Do not explicitly reset target for KeepTargetOnMove vehicles when issued move command.
		if (pExt->TypeExtData->KeepTargetOnMove && pTechno->Target)
		{
			GET(AbstractClass*, pTarget, EBX);

			if (!pTarget && pTechno->IsCloseEnoughToAttack(pTechno->Target))
			{
				auto const pDestination = pThis->MegaMission.Destination.As_Abstract();
				pTechno->SetDestination(pDestination, true);
				pExt->KeepTargetOnMove = true;

				return SkipGameCode;
			}
		}
	}

	pExt->KeepTargetOnMove = false;

	return 0;
}

#pragma endregion

#pragma region Controllability

DEFINE_HOOK_AGAIN(0x4C6D4D, EventClass_RespondToEvent_CheckControllability, 0x8)  // PowerOff
DEFINE_HOOK_AGAIN(0x4C71CA, EventClass_RespondToEvent_CheckControllability, 0x8)  // MegaMission
DEFINE_HOOK_AGAIN(0x4C74CB, EventClass_RespondToEvent_CheckControllability, 0x8)  // Idle
DEFINE_HOOK_AGAIN(0x4C7859, EventClass_RespondToEvent_CheckControllability, 0x8)  // Scatter
DEFINE_HOOK_AGAIN(0x4C76BC, EventClass_RespondToEvent_CheckControllability, 0x8)  // Deploy
DEFINE_HOOK_AGAIN(0x4C6F12, EventClass_RespondToEvent_CheckControllability, 0x8)  // Sell
DEFINE_HOOK(0x4C6CF0, EventClass_RespondToEvent_CheckControllability, 0x8)  // PowerOn
{
	enum { SkipGameCode = 0x4C6D42 };

	GET(EventClass* const, pThis, ESI);

	auto const pTechno = pThis->MegaMission.Whom.As_Techno();

	if (!pTechno)
		return SkipGameCode;

	auto const pHouse = pTechno->GetOwningHouse();

	if (!TechnoExt::CanReceiveEvent(pTechno, pHouse))
		return SkipGameCode;

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x43B150, TechnoClass_PsychicSensorCheck_PsychicDetectable, 0x6)
{
	GET(TechnoClass*, pThis, ECX);

	if (!TechnoExt::Fetch(pThis)->TypeExtData->PsychicDetectable)
	{
		R->EAX(0);
		return 0x43B4B0;
	}

	return 0;
}

DEFINE_HOOK(0x738B67, UnitClass_DefaultToGuardAreaModes, 0x6)
{
	enum { Continue = 0x738B6D, GoAreaGuardDecision = 0x738BA4, GoGuard = 0x738C98 };

	GET(TechnoClass* const, pThis, ESI);
	auto const pType = pThis->GetTechnoType();

	if (pType->Gunner)
	{
		auto const pTypeExt = TechnoTypeExt::Fetch(pType);
		bool const hasExplicit = pThis->Owner->IQLevel2 >= RulesClass::Instance->GuardArea || pType->DefaultToGuardArea || pThis->HasAbility(Ability::GuardArea);
		auto const& modes = pThis->Owner->IsControlledByHuman() ? pTypeExt->DefaultToGuardArea_Modes : pTypeExt->DefaultToGuardArea_AIModes;

		if (hasExplicit && !modes.empty() && (modes.size() != 1 || modes[0] != -1))
			return modes.Contains(pThis->CurrentWeaponNumber) ? GoAreaGuardDecision : GoGuard;

	}

	return 0;
}

#pragma region PlanningNodeLimit

// Same ceiling as MaxPlanningOrderUnits in Ext/Event/Hooks.cpp: one route may not hold more than a
// single order can carry.
constexpr int MaxPlanningNodes = 256;

DEFINE_HOOK(0x6384DC, TechnoClass_AddPlanningNode_MaxNodes, 0x5)
{
	enum { AddUnit = 0x638477, Refuse = 0x6384E1 };

	GET(const int, count, EAX);

	return static_cast<unsigned int>(count) < static_cast<unsigned int>(MaxPlanningNodes)
		? AddUnit
		: Refuse;
}

DEFINE_HOOK(0x6383B4, TechnoClass_AddPlanningNode_MaxNodesWarning, 0x6)
{
	enum { StoreFullState = 0x6383BA, Continue = 0x6383C4 };

	GET(PlanningTokenClass* const, pToken, EBP);

	if (!pToken)
		return 0;

	return pToken->PlanningNodes.Count == MaxPlanningNodes - 1
		? StoreFullState
		: Continue;
}

#pragma endregion
