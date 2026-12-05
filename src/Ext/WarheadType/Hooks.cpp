#include "Body.h"

#include <Ext/Techno/Body.h>
#include <Ext/Scenario/Body.h>

#pragma region Detonation

DEFINE_HOOK(0x46920B, BulletClass_Detonate, 0x6)
{
	GET(BulletClass* const, pBullet, ESI);
	GET_BASE(const CoordStruct*, pCoords, 0x8);

	auto const pWHExt = WarheadTypeExt::Fetch(pBullet->WH);
	auto const pBulletExt = BulletExt::Fetch(pBullet);
	auto const pOwner = pBullet->Owner;
	auto const pHouse = pOwner ? pOwner->Owner : nullptr;
	auto const pDecidedHouse = pHouse ? pHouse : pBulletExt->FirerHouse;
	pWHExt->Detonate(pOwner, pDecidedHouse, pBulletExt, *pCoords);
	pWHExt->InDamageArea = false;

	return 0;
}

// Customize Jumpjet properties on warhead
DEFINE_HOOK(0x4696CE, BulletClass_Detonate_ImbueLocomotor, 0x6)
{
	enum { SkipGameCode = 0x469AA4 };

	GET(BulletClass* const, pBullet, ESI);
	GET(FootClass* const, pTarget, EDI);
	const auto pTargetUnit = abstract_cast<UnitClass*, true>(pTarget);

	if (pTargetUnit
		&& (pTargetUnit->Deploying || pTargetUnit->Undeploying || (pTargetUnit->Type->IsSimpleDeployer && pTargetUnit->CurrentMission == Mission::Unload)))
		return SkipGameCode;

	if (pTarget->GetTechnoType()->JumpJet && pTarget->Locomotor && pTarget->Locomotor->Is_Moving_Now())
		return SkipGameCode;

	const auto pWH = pBullet->WH;

	WarheadTypeExt::LocomotorWarhead = pWH;
	pBullet->Owner->ImbueLocomotor(pTarget, pWH->Locomotor);
	WarheadTypeExt::LocomotorWarhead = nullptr;
	return SkipGameCode;
}

DEFINE_HOOK(0x489286, MapClass_DamageArea, 0x6)
{
	GET_BASE(const WarheadTypeClass*, pWH, 0xC);
	auto const pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->InDamageArea)
	{
		GET(const CoordStruct*, pCoords, ECX);
		GET_BASE(TechnoClass*, pOwner, 0x8);
		GET_BASE(HouseClass*, pHouse, 0x14);

		auto const pDecidedHouse = !pHouse && pOwner ? pOwner->Owner : pHouse;
		pWHExt->Detonate(pOwner, pDecidedHouse, nullptr, *pCoords);
	}

	return 0;
}

// Cylinder CellSpread
DEFINE_HOOK(0x489430, MapClass_DamageArea_Cylinder_1, 0x7)
{
	//GET(int, nDetoCrdZ, EDX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET_STACK(const int, nVictimCrdZ, STACK_OFFSET(0xE0, -0x5C));

	const auto pWHExt = WarheadTypeExt::TryFetch(pWH);

	if (pWHExt && pWHExt->CellSpread_Cylinder)
		R->EDX(nVictimCrdZ);

	return 0;
}

DEFINE_HOOK(0x4894C1, MapClass_DamageArea_Cylinder_2, 0x5)
{
	//GET(int, nDetoCrdZ, EDX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(const int, nVictimCrdZ, ESI);

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->CellSpread_Cylinder)
		R->EDX(nVictimCrdZ);

	return 0;
}

DEFINE_HOOK(0x48979C, MapClass_DamageArea_Cylinder_3, 0x8)
{
	//GET(int, nDetoCrdZ, ECX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(const int, nVictimCrdZ, EDX);

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->CellSpread_Cylinder)
		R->ECX(nVictimCrdZ);

	return 0;
}

DEFINE_HOOK(0x4897C3, MapClass_DamageArea_Cylinder_4, 0x5)
{
	//GET(int, nDetoCrdZ, ECX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(const int, nVictimCrdZ, EDX);

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->CellSpread_Cylinder)
		R->ECX(nVictimCrdZ);

	return 0;
}

DEFINE_HOOK(0x48985A, MapClass_DamageArea_Cylinder_5, 0x5)
{
	//GET(int, nDetoCrdZ, ECX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(const int, nVictimCrdZ, EDX);

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->CellSpread_Cylinder)
		R->ECX(nVictimCrdZ);

	return 0;
}

DEFINE_HOOK(0x4898BF, MapClass_DamageArea_Cylinder_6, 0x5)
{
	//GET(int, nDetoCrdZ, EDX);
	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(const int, nVictimCrdZ, ECX);

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->CellSpread_Cylinder)
		R->EDX(nVictimCrdZ);

	return 0;
}

// AffectsAir and AffectsGround
DEFINE_HOOK(0x489416, MapClass_DamageArea_CheckHeight_1, 0x6)
{
	enum { SkipThisObject = 0x489547 };

	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(ObjectClass*, pObject, EBX);

	if (!pObject)
		return 0;

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->AffectsAir && pWHExt->AffectsGround)
		return 0;

	if ((pWHExt->AffectsAir && pObject->IsInAir()) || (pWHExt->AffectsGround && !pObject->IsInAir()))
		return 0;

	return SkipThisObject;
}

DEFINE_HOOK(0x489710, MapClass_DamageArea_CheckHeight_2, 0x7)
{
	enum { SkipThisObject = 0x4899B3 };

	GET_BASE(WarheadTypeClass* const, pWH, 0xC);
	GET(ObjectClass*, pObject, ESI);

	if (!pObject)
		return 0;

	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pWHExt->AffectsAir && pWHExt->AffectsGround)
		return 0;

	if ((pWHExt->AffectsAir && pObject->IsInAir()) || (pWHExt->AffectsGround && !pObject->IsInAir()))
		return 0;

	return SkipThisObject;
}

#pragma endregion

DEFINE_HOOK(0x48A551, WarheadTypeClass_AnimList_SplashList, 0x6)
{
	GET(WarheadTypeClass* const, pThis, ESI);
	GET(const int, nDamage, EDI);

	auto const pWHExt = WarheadTypeExt::Fetch(pThis);
	auto const animTypes = pWHExt->SplashList.GetElements(RulesClass::Instance->SplashList);
	pWHExt->Splashed = true;

	const int idx = pWHExt->SplashList_PickRandom
		? ScenarioClass::Instance->Random.RandomRanged(0, animTypes.size() - 1)
		: std::min(animTypes.size() * 35 - 1, (size_t)nDamage) / 35;

	R->EAX(animTypes.size() > 0 ? animTypes[idx] : nullptr);
	return 0x48A5AD;
}

DEFINE_HOOK(0x48A5BD, SelectDamageAnimation_PickRandom, 0x6)
{
	GET(WarheadTypeClass* const, pThis, ESI);
	auto const pWHExt = WarheadTypeExt::Fetch(pThis);

	return pWHExt->AnimList_PickRandom ? 0x48A5C7 : 0;
}

DEFINE_HOOK(0x48A5B3, SelectDamageAnimation_CritAnim, 0x6)
{
	GET(WarheadTypeClass* const, pThis, ESI);
	GET(const int, nDamage, EDI);

	auto const pWHExt = WarheadTypeExt::Fetch(pThis);

	if (pWHExt->Crit_Active && pWHExt->Crit_AnimList.size()
		&& !pWHExt->Crit_AnimOnAffectedTargets.Get(RulesExt::Global()->Crit_AnimOnAffectedTargets))
	{
		const int idx = pThis->EMEffect || pWHExt->Crit_AnimList_PickRandom.Get(pWHExt->AnimList_PickRandom)
			? ScenarioClass::Instance->Random.RandomRanged(0, pWHExt->Crit_AnimList.size() - 1)
			: std::min(pWHExt->Crit_AnimList.size() * 25 - 1, (size_t)nDamage) / 25;

		R->EAX(pWHExt->Crit_AnimList[idx]);
		return 0x48A5AD;
	}

	return 0;
}

DEFINE_HOOK(0x4896EC, Explosion_Damage_DamageSelf, 0x6)
{
	enum { SkipCheck = 0x489702 };

	GET_BASE(WarheadTypeClass*, pWarhead, 0xC);

	if (auto const pWHExt = WarheadTypeExt::TryFetch(pWarhead))
	{
		if (pWHExt->AllowDamageOnSelf.Get(RulesExt::Global()->AllowDamageOnSelf))
			return SkipCheck;
	}
	else if (RulesExt::Global()->AllowDamageOnSelf)
	{
		return SkipCheck;
	}

	return 0;
}

DEFINE_HOOK(0x44224F, BuildingClass_ReceiveDamage_DamageSelf, 0x5)
{
	enum { SkipCheck = 0x442268 };

	REF_STACK(args_ReceiveDamage const, receiveDamageArgs, STACK_OFFSET(0x9C, 0x4));

	if (auto const pWHExt = WarheadTypeExt::TryFetch(receiveDamageArgs.WH))
	{
		if (pWHExt->AllowDamageOnSelf.Get(RulesExt::Global()->AllowDamageOnSelf))
			return SkipCheck;
	}
	else if (RulesExt::Global()->AllowDamageOnSelf)
	{
		return SkipCheck;
	}

	return 0;
}

#pragma region Fix_WW_Strength_ReceiveDamage_C4Warhead_Misuses

// Suicide=yes behavior on WeaponTypes
DEFINE_HOOK(0x6FDDCA, TechnoClass_Fire_Suicide, 0xA)
{
	GET(TechnoClass* const, pThis, ESI);

	R->EAX(pThis->ReceiveDamage(&pThis->Health, 0, RulesClass::Instance->C4Warhead,
		nullptr, true, false, nullptr));

	return 0x6FDE03;
}

// Kill the vxl unit when flipped over
DEFINE_HOOK(0x70BC6F, TechnoClass_UpdateRigidBodyKinematics_KillFlipped, 0xA)
{
	GET(TechnoClass* const, pThis, ESI);

	R->EAX(pThis->ReceiveDamage(&pThis->Health, 0, RulesClass::Instance->C4Warhead,
		pThis->DirectRockerLinkedUnit, true, false, nullptr));

	return 0x70BCA4;
}

// TODO:
// 0x4425C0, BuildingClass_ReceiveDamage_MaybeKillRadioLinks, 0x6
// 0x501477, HouseClass_IHouse_AllToHunt_KillMCInsignificant, 0xA
// 0x7187D2, TeleportLocomotionClass_7187A0_IronCurtainFuckMeUp, 0x8
// 0x718B1E

#pragma endregion Fix_WW_Strength_ReceiveDamage_C4Warhead_Misuse

DEFINE_HOOK(0x48A4F3, SelectDamageAnimation_NegativeZeroDamage, 0x6)
{
	enum { SkipGameCode = 0x48A507, NoAnim = 0x48A618 };

	GET(int, damage, ECX);
	GET(WarheadTypeClass* const, warhead, EDX);

	if (!warhead)
		return NoAnim;

	auto const pWHExt = WarheadTypeExt::Fetch(warhead);

	pWHExt->Splashed = false;

	if (damage == 0 && !pWHExt->CreateAnimsOnZeroDamage.Get(RulesExt::Global()->CreateAnimsOnZeroDamage))
		return NoAnim;
	else if (damage < 0)
		damage = -damage;

	R->EDI(damage);
	R->ESI(warhead);
	return SkipGameCode;
}

#pragma region NegativeDamageModifiers

namespace NegativeDamageTemp
{
	bool ApplyNegativeDamageModifiers = false;
}

DEFINE_HOOK(0x4891AF, GetTotalDamage_NegativeDamageModifiers1, 0x6)
{
	enum { ApplyModifiers = 0x4891C6 };

	GET(WarheadTypeClass* const, pWarhead, EDI);
	GET(const int, damage, ESI);

	auto const pWHExt = WarheadTypeExt::Fetch(pWarhead);

	if (damage < 0 && pWHExt->ApplyModifiersOnNegativeDamage.Get(RulesExt::Global()->ApplyModifiersOnNegativeDamage))
	{
		NegativeDamageTemp::ApplyNegativeDamageModifiers = true;
		return ApplyModifiers;
	}

	return 0;
}

DEFINE_HOOK(0x48922D, GetTotalDamage_NegativeDamageModifiers2, 0x5)
{
	enum { SkipGameCode = 0x489235 };

	GET(const int, damage, ESI);

	if (NegativeDamageTemp::ApplyNegativeDamageModifiers)
	{
		NegativeDamageTemp::ApplyNegativeDamageModifiers = false;
		R->ECX(damage);
	}
	else
	{
		R->ECX(damage < 0 ? 0 : damage);
	}

	return SkipGameCode;
}

#pragma endregion

DEFINE_HOOK(0x701A54, TechnoClass_ReceiveDamage_PenetratesIronCurtain, 0x6)
{
	enum { AllowDamage = 0x701AAD, Invulnerable = 0x701A5C };

	GET(TechnoClass*, pThis, ESI);
	GET(const int*, damage, EBX);
	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0xC4, 0xC));

	const int returnValue = WarheadTypeExt::Fetch(pWarhead)->CanAffectInvulnerable(pThis, *damage);

	if (returnValue == -1)
		return Invulnerable;
	else if (returnValue == 1)
		return AllowDamage;

	return 0;
}

DEFINE_HOOK(0x489968, Explosion_Damage_PenetratesIronCurtain, 0x5)
{
	enum { BypassInvulnerability = 0x48996D };

	GET_BASE(WarheadTypeClass*, pWarhead, 0xC);

	if (WarheadTypeExt::Fetch(pWarhead)->PenetratesIronCurtain)
		return BypassInvulnerability;

	return 0;
}

DEFINE_HOOK(0x489B49, MapClass_DamageArea_Rocker, 0xA)
{
	GET_BASE(WarheadTypeClass*, pWH, 0xC);
	GET_STACK(const int, damage, STACK_OFFSET(0xE0, -0xBC));

	auto const pWHExt = WarheadTypeExt::Fetch(pWH);
	double rocker = pWHExt->Rocker_AmplitudeOverride.Get(damage);
	rocker *= 0.01 * pWHExt->Rocker_AmplitudeMultiplier;

	_asm fld rocker

	return 0x489B53;
}

#pragma region MergeBuildingDamage

DEFINE_HOOK(0x4899DA, DamageArea_DamageBuilding_CauseMergeBuildingDamage, 0x7)
{
	GET_BASE(WarheadTypeClass* const, pWH, 0x0C);

	if (!WarheadTypeExt::Fetch(pWH)->MergeBuildingDamage.Get(RulesExt::Global()->MergeBuildingDamage))
		return 0;

	struct DamageGroup
	{
		ObjectClass* Target;
		int Distance;
	};

	GET_STACK(const DynamicVectorClass<DamageGroup*>, groups, STACK_OFFSET(0xE0, -0xA8));
	GET_STACK(const bool, invincibleWithoutPenetrateAndCloseTo, STACK_OFFSET(0xE0, -0xC9));
	GET_STACK(const int, baseDamage, STACK_OFFSET(0xE0, -0xBC));
	GET_BASE(TechnoClass* const, pAttacker, 0x08);
	GET_BASE(HouseClass* const, pAttackHouse, 0x14);

	// Because during the process of causing damage, fragments may be generated that need to continue causing damage, resulting in nested calls
	// to this function. Therefore, a single global variable cannot be used to store this data.
	std::unordered_map<BuildingClass*, double> MapBuildings;
	{
		const auto cellSpread = Game::F2I(pWH->CellSpread * Unsorted::LeptonsPerCell);
		const auto percentDifference = 1.0 - pWH->PercentAtMax; // Vanilla will first multiply the damage and round it up, but we don't need to.

		for (const auto& group : groups)
		{
			if (const auto pBuilding = abstract_cast<BuildingClass*>(group->Target))
			{
				if (group->Distance > cellSpread)
					continue;

				// Calculate the distance damage ratio in advance
				const auto multiplier = (cellSpread && percentDifference) ? 1.0 - (percentDifference * group->Distance / cellSpread) : 1.0;
				MapBuildings[pBuilding] += multiplier > 0 ? multiplier : 0;
			}
		}
	}

	for (const auto& group : groups) // Causing damage to the building alone and avoiding repeated injuries later.
	{
		if (const auto pBuilding = abstract_cast<BuildingClass*>(group->Target))
		{
			if (pBuilding->IsAlive
				&& !pBuilding->Type->InvisibleInGame
				&& (!invincibleWithoutPenetrateAndCloseTo || pBuilding->IsIronCurtained())
				&& pBuilding->Health > 0
				&& pBuilding->IsOnMap
				&& !pBuilding->InLimbo
				&& MapBuildings.contains(pBuilding))
			{
				auto receiveDamage = Game::F2I(baseDamage * MapBuildings[pBuilding]);
				MapBuildings.erase(pBuilding);

				if (!receiveDamage && baseDamage)
					receiveDamage = Math::sgn(baseDamage);

				// Set the distance coefficient to 0
				pBuilding->ReceiveDamage(&receiveDamage, 0, pWH, pAttacker, false, false, pAttackHouse);
			}
		}
	}

	return 0;
}

DEFINE_HOOK(0x489A1B, DamageArea_DamageBuilding_SkipVanillaBuildingDamage, 0x6)
{
	enum { SkipGameCode = 0x489AC1 };

	GET_BASE(WarheadTypeClass* const, pWH, 0x0C);

	return WarheadTypeExt::Fetch(pWH)->MergeBuildingDamage.Get(RulesExt::Global()->MergeBuildingDamage) ? SkipGameCode : 0;
}

#pragma endregion

#pragma region Nonprovocative

// Do not retaliate against being hit by these Warheads.
DEFINE_HOOK(0x708B0B, TechnoClass_AllowedToRetaliate_Nonprovocative, 0x5)
{
	enum { SkipEvents = 0x708B17 };

	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x18, 0x8));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

// Do not spring 'attacked' trigger events by these Warheads.
DEFINE_HOOK(0x5F57CF, ObjectClass_ReceiveDamage_Nonprovocative, 0x6)
{
	enum { SkipEvents = 0x5F580C };

	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x24, 0xC));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

// Do not consider ToProtect technos hit by weapon as having been attacked e.g provoking response from AI.
DEFINE_HOOK(0x7027E6, TechnoClass_ReceiveDamage_Nonprovocative, 0x8)
{
	enum { SkipGameCode = 0x7027EE };

	GET(TechnoClass*, pThis, ESI);
	GET(TechnoClass*, pSource, EAX);
	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0xC4, 0xC));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);

	if (!pTypeExt->Nonprovocative)
	{
		pThis->BaseIsAttacked(pSource);

		return SkipGameCode;
	}

	return SkipGameCode;
}

// Do not consider Whiner=true team members hit by weapon as having been attacked e.g provoking response from AI.
DEFINE_HOOK(0x4D7493, FootClass_ReceiveDamage_Nonprovocative, 0x5)
{
	enum { SkipChecks = 0x4D74CD, SkipEvents = 0x4D74A3 };

	GET(TechnoClass*, pSource, EBX);
	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x1C, 0xC));

	if (!pSource)
		return SkipChecks;

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

// Suppress harvester under attack notification - Also covered by Ares' Malicious.
DEFINE_HOOK(0x7384BD, UnitClass_ReceiveDamage_Nonprovocative, 0x6)
{
	enum { SkipEvents = 0x738535 };

	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x44, 0xC));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

// Do not consider buildings hit by weapon as having been attacked e.g provoking response from AI.
DEFINE_HOOK(0x442290, BuildingClass_ReceiveDamage_Nonprovocative1, 0x6)
{
	enum { SkipEvents = 0x4422C1 };

	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x9C, 0xC));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

DEFINE_HOOK(0x442368, BuildingClass_ReceiveDamage_Immune_FakeEngineer, 0x7)
{
	enum { BypassImmuneExit = 0x4423A3 };

	GET(BuildingClass*, pThis, ESI);
	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x9C, 0xC));

	if (pThis && pWarhead)
	{
		auto const pWHExt = WarheadTypeExt::Fetch(pWarhead);
		if (pWHExt->FakeEngineer_CanCaptureBuildings
			|| pWHExt->FakeEngineer_CanRepairBridges
			|| pWHExt->FakeEngineer_CanDestroyBridges
			|| pWHExt->FakeEngineer_BombDisarm)
		{
			return BypassImmuneExit;
		}
	}

	return 0;
}

DEFINE_HOOK(0x4423B7, BuildingClass_ReceiveDamage_BridgeRepairHut, 0xC)
{
	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x9C, 0xC));
	GET_STACK(TechnoClass*, pSource, STACK_OFFSET(0x9C, 0x10));
	GET_STACK(HouseClass*, pHouse, STACK_OFFSET(0x9C, 0x18));
	GET(BuildingClass*, pThis, ESI);

	if (pThis && pWarhead)
	{
		auto const pWHExt = WarheadTypeExt::ExtMap.Find(pWarhead);
		const bool isBridgeDestroyed = MapClass::Instance.IsLinkedBridgeDestroyed(pThis->GetMapCoords());

		if (!isBridgeDestroyed && pWHExt->FakeEngineer_CanDestroyBridges)
		{
			TechnoExt::RepairOrDestroyBridgeHut(pThis, pSource, pHouse, true);
		}
		else if (isBridgeDestroyed && pWHExt->FakeEngineer_CanRepairBridges)
		{
			TechnoExt::RepairOrDestroyBridgeHut(pThis, pSource, pHouse, false);
		}
	}

	return 0;
}

// Suppress all events and alerts that come from attacking a building, unlike Ares' Malicious this includes all EVA notifications AND events
DEFINE_HOOK(0x442956, BuildingClass_ReceiveDamage_Nonprovocative2, 0x6)
{
	enum { SkipEvents = 0x442980 };

	GET_STACK(WarheadTypeClass*, pWarhead, STACK_OFFSET(0x9C, 0xC));

	auto const pTypeExt = WarheadTypeExt::Fetch(pWarhead);
	return pTypeExt->Nonprovocative ? SkipEvents : 0;
}

#pragma endregion

DEFINE_HOOK(0x4D73DE, FootClass_ReceiveDamage_RemoveParasite, 0x5)
{
	enum { Continue = 0x4D73E3, Skip = 0x4D7413 };

	GET(WarheadTypeClass*, pWarhead, EBP);
	GET(const int*, damage, EDI);

	const auto pTypeExt = WarheadTypeExt::Fetch(pWarhead);

	if (!pTypeExt->RemoveParasite.Get(*damage < 0))
		return Skip;

	GET(FootClass*, pParasite, EDX);
	const auto pParasiteType = pParasite->GetTechnoType();

	if (pTypeExt->RemoveParasite_Disallow.Contains(pParasiteType)
		|| (!pTypeExt->RemoveParasite_Allow.empty() && !pTypeExt->RemoveParasite_Allow.Contains(pParasiteType)))
		return Skip;

	return Continue;
}

#pragma region UnlimboDetonate

namespace UnlimboDetonateFireTemp
{
	BulletClass* Bullet;
	bool InSelected;
	bool InLimbo;
}

DEFINE_HOOK(0x6FE562, TechnoClass_Fire_SetContext, 0x6)
{
	GET(TechnoClass* const, pThis, ESI);
	GET(BulletClass* const, pBullet, EAX);

	UnlimboDetonateFireTemp::Bullet = pBullet;
	UnlimboDetonateFireTemp::InSelected = pThis->IsSelected;
	UnlimboDetonateFireTemp::InLimbo = pThis->InLimbo;

	return 0;
}

DEFINE_HOOK(0x6FF7FF, TechnoClass_Fire_UnlimboDetonate, 0x6)
{
	GET(TechnoClass* const, pThis, ESI);
	GET(WarheadTypeClass* const, pWH, EAX);

	const auto pBullet = UnlimboDetonateFireTemp::Bullet;
	const auto pWHExt = WarheadTypeExt::Fetch(pWH);

	if (pThis->IsAlive && pThis->Health > 0 && pBullet
		&& !UnlimboDetonateFireTemp::InLimbo && !pWH->Parasite && pWHExt->UnlimboDetonate)
	{
		if (pWHExt->UnlimboDetonate_KeepSelected)
		{
			const auto pExt = TechnoExt::Fetch(pThis);
			pExt->IsSelected = UnlimboDetonateFireTemp::InSelected;

			auto& vec = ScenarioExt::Global()->LimboLaunchers;
			const auto it = std::find(vec.begin(), vec.end(), pExt);

			if (it == vec.end())
				vec.push_back(pExt);
		}

		pBullet->Owner = pThis;
	}

	return 0;
}

DEFINE_HOOK(0x48DC90, MapClass_UnselectAll_ClearLimboLaunchers, 0x5)
{
	auto& vec = ScenarioExt::Global()->LimboLaunchers;

	if (!vec.empty())
	{
		for (const auto pExt : vec)
		{
			pExt->IsSelected = false;
		}

		vec.clear();
	}

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x701D6B, TechnoClass_ReceiveDamage_Psychedelic, 0x6)
{
	enum { SkipGameCode = 0x701D71, StopBerzerk = 0x701DBA };

	GET(TechnoClass*, pThis, ESI);
	GET(WarheadTypeClass*, pWH, EBP);
	GET(const int, damage, EAX);

	auto const pWHExt = WarheadTypeExt::Fetch(pWH);
	auto const stackingMode = pWHExt->Psychedelic_StackingMode.Get(RulesExt::Global()->Psychedelic_StackingMode);
	EnumFunctions::CalcValueWithStackingMode(pThis->BerzerkDurationLeft, damage, stackingMode);

	// Prevent berzerk if the duration is not positive after the calculation
	// 0 Damage can't trigger a berzerk already, so it's save to bail out like this
	if (pThis->BerzerkDurationLeft <= 0)
		return StopBerzerk;

	return SkipGameCode;
}
