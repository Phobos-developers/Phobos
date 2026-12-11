#include "Body.h"
#include <Ext/Anim/Body.h>
#include <Ext/Techno/Body.h>
#include <Ext/WeaponType/Body.h>
#include <unordered_set>

// has everything inited except SpawnNextAnim at this point
DEFINE_HOOK(0x466556, BulletClass_Init, 0x6)
{
	GET(BulletClass*, pThis, ECX);

	// No extension while a savegame is loading: either it comes from the extension
	// stream, or the bullet is one the game is creating as part of the load and its
	// extension - and this initialization with it - follows once the load settles.
	if (auto const pExt = BulletExt::TryFetch(pThis))
		pExt->InitializeState();

	return 0;
}

// The state a bullet's extension gets when the bullet itself is initialized. Also run
// for extensions allocated after the fact, for bullets the game created while a
// savegame was loading.
void BulletExt::InitializeState()
{
	auto const pThis = this->OwnerObject();

	if (pThis->Owner)
	{
		this->FirerHouse = pThis->Owner->Owner;
		this->FirepowerMult = TechnoExt::GetCurrentFirepowerMultiplier(pThis->Owner);
	}

	auto const pType = pThis->Type;

	if (!pType)
		return;

	this->CurrentStrength = pType->Strength;
	this->TypeExtData = BulletTypeExt::Fetch(pType);

	if (!pType->Inviso)
		this->InitializeLaserTrails();
}

// Set in BulletClass::AI and guaranteed to be valid within it.
namespace BulletAITemp
{
	BulletExt* ExtData;
	BulletTypeExt* TypeExtData;
}

DEFINE_HOOK(0x4666F7, BulletClass_AI, 0x6)
{
	enum { Detonate = 0x467E53 };

	GET(BulletClass*, pThis, EBP);

	const auto pBulletExt = BulletExt::Fetch(pThis);
	const auto pBulletTypeExt = pBulletExt->TypeExtData;
	BulletAITemp::ExtData = pBulletExt;
	BulletAITemp::TypeExtData = pBulletTypeExt;

	if (pBulletExt->InterceptedStatus & InterceptedStatus::Targeted)
	{
		if (const auto pTarget = abstract_cast<BulletClass*>(pThis->Target))
		{
			const auto pTargetExt = BulletExt::Fetch(pTarget);

			if (!pTargetExt->TypeExtData->Armor.isset())
				pTargetExt->InterceptedStatus |= InterceptedStatus::Locked;
		}
	}

	if (pBulletExt->InterceptedStatus & InterceptedStatus::Intercepted)
	{
		if (const auto pTarget = abstract_cast<BulletClass*>(pThis->Target))
			BulletExt::Fetch(pTarget)->InterceptedStatus &= ~InterceptedStatus::Locked;

		if (pBulletExt->DetonateOnInterception)
			pThis->Detonate(pThis->GetCoords());

		pThis->Limbo();
		pThis->UnInit();

		const auto pTechno = pThis->Owner;
		const auto pWeapon = pThis->WeaponType;

		if (pTechno
			&& pTechno->InLimbo
			&& pWeapon
			&& pWeapon->LimboLaunch)
		{
			pThis->SetTarget(nullptr);
			auto damage = pTechno->Health * 2;
			pTechno->SetLocation(pThis->GetCoords());
			pTechno->ReceiveDamage(&damage, 0, RulesClass::Instance->C4Warhead, nullptr, true, false, nullptr);
		}
	}

	// Because the laser trails will be drawn before the calculation of changing the velocity direction in each frame.
	// This will cause the laser trails to be drawn in the wrong position too early, resulting in a visual appearance resembling a "bouncing".
	// Let trajectories draw their own laser trails after the Trajectory's OnEarlyUpdate() to avoid predicting incorrect positions or pass through targets.
	if (const auto pTraj = pBulletExt->Trajectory.get())
	{
		if (pTraj->OnEarlyUpdate() && !pThis->SpawnNextAnim)
			return Detonate;
	}
	else
	{
		if (pBulletExt->CheckOnEarlyUpdate() && !pThis->SpawnNextAnim)
			return Detonate;

		if (pBulletExt->LaserTrails.size())
		{
			const CoordStruct location = pThis->GetCoords();
			const BulletVelocity& velocity = pThis->Velocity;

			// We adjust LaserTrails to account for vanilla bug of drawing stuff one frame ahead.
			// Pretty meh solution but works until we fix the bug - Kerbiter
			const CoordStruct drawnCoords
			{
				(int)(location.X + velocity.X),
				(int)(location.Y + velocity.Y),
				(int)(location.Z + velocity.Z)
			};

			for (const auto& pTrail : pBulletExt->LaserTrails)
			{
				// We insert initial position so the first frame of trail doesn't get skipped - Kerbiter
				// TODO move hack to BulletClass creation
				if (!pTrail->LastLocation.isset())
					pTrail->LastLocation = location;

				pTrail->Update(drawnCoords);
			}
		}
	}

	if (pThis->HasParachute)
	{
		int fallRate = pBulletExt->ParabombFallRate - pBulletTypeExt->Parachuted_FallRate;
		const int maxFallRate = pBulletTypeExt->Parachuted_MaxFallRate.Get(RulesClass::Instance->ParachuteMaxFallRate);

		if (fallRate < maxFallRate)
			fallRate = maxFallRate;

		pBulletExt->ParabombFallRate = fallRate;
		pThis->FallRate = fallRate;
	}

	return 0;
}

DEFINE_HOOK(0x466897, BulletClass_AI_Trailer, 0x6)
{
	enum { SkipGameCode = 0x4668BD };

	GET(BulletClass*, pThis, EBP);
	REF_STACK(const CoordStruct, coords, STACK_OFFSET(0x1A8, -0x184));

	auto const pTrailerAnim = GameCreate<AnimClass>(pThis->Type->Trailer, coords, 1, 1);
	auto const pTrailerAnimExt = AnimExt::Fetch(pTrailerAnim);
	auto const pOwner = pThis->Owner ? pThis->Owner->Owner : BulletAITemp::ExtData->FirerHouse;
	AnimExt::SetAnimOwnerHouseKind(pTrailerAnim, pOwner, nullptr, false, true);
	pTrailerAnimExt->SetInvoker(pThis->Owner);

	return SkipGameCode;
}

// Inviso bullets behave differently in BulletClass::AI when their target is bullet and
// seemingly (at least partially) adopt characteristics of a vertical projectile.
// This is a potentially slightly hacky solution to that, as proper solution
// would likely require making sense of BulletClass::AI and ain't nobody got time for that.
DEFINE_HOOK(0x4668BD, BulletClass_AI_Interceptor_InvisoSkip, 0x6)
{
	enum { DetonateBullet = 0x467F9B };

	GET(BulletClass*, pThis, EBP);

	if (auto const pExt = BulletAITemp::ExtData)
	{
		if (pThis->Type->Inviso && pExt->InterceptorTechnoType)
			return DetonateBullet;
	}

	return 0;
}

DEFINE_HOOK(0x466B51, BulletClass_AI_GetTargetCoords, 0xB)
{
	enum { SkipGameCode = 0x466B67 };

	GET(BulletClass*, pThis, EBP);

	if (!BulletTypeExt::Fetch(pThis->Type)->MissileKeepTargetCoord.Get(RulesExt::Global()->MissileKeepTargetCoord))
		return 0;

	GET(AbstractClass*, pTarget, ECX);
	LEA_STACK(CoordStruct*, outBuffer, STACK_OFFSET(0x1A8, -0x100));

	if (!pTarget)
		*outBuffer = pThis->TargetCoords;
	else if (const auto pTargetObject = abstract_cast<ObjectClass*>(pTarget))
		*outBuffer = pThis->TargetCoords = pTargetObject->GetTargetCoords();
	else
		*outBuffer = pThis->TargetCoords = pTarget->GetCenterCoords();

	R->EAX(outBuffer);
	return SkipGameCode;
}

DEFINE_HOOK(0x466B83, BulletClass_AI_GetTargetCoords2, 0x6)
{
	enum { SkipGameCode = 0x466BAF };

	GET(BulletClass*, pThis, EBP);

	if (!BulletTypeExt::Fetch(pThis->Type)->MissileKeepTargetCoord.Get(RulesExt::Global()->MissileKeepTargetCoord))
		return 0;

	return SkipGameCode;
}

DEFINE_HOOK(0x466EA5, BulletClass_AI_MissileSafetyAltitude, 0x6)
{
	enum { SkipDestroy = 0x466EB6, SetDestroy = 0x466EAD };

	GET(const int, height, EAX);
	GET(BulletClass*, pThis, EBP);

	const auto altitude = BulletTypeExt::Fetch(pThis->Type)->MissileSafetyAltitude.Get(RulesClass::Instance->MissileSafetyAltitude);

	return height < altitude ? SkipDestroy : SetDestroy;
}

#pragma region Gravity

#define APPLYGRAVITY(pType)\
auto const nGravity = BulletTypeExt::GetAdjustedGravity(pType);\
__asm { fld nGravity };\

DEFINE_HOOK(0x4671B9, BulletClass_AI_ApplyGravity, 0x6)
{
	GET(BulletTypeClass* const, pType, EAX);

	APPLYGRAVITY(pType);

	return 0x4671BF;
}

DEFINE_HOOK(0x6F7481, TechnoClass_Targeting_ApplyGravity, 0x6)
{
	GET(WeaponTypeClass* const, pWeaponType, EDX);

	APPLYGRAVITY(pWeaponType->Projectile);

	return 0x6F74A4;
}

DEFINE_HOOK(0x6FDAA6, TechnoClass_FireAngle_6FDA00_ApplyGravity, 0x5)
{
	GET(WeaponTypeClass* const, pWeaponType, EDI);

	APPLYGRAVITY(pWeaponType->Projectile);

	return 0x6FDACE;
}

DEFINE_HOOK(0x6FECB2, TechnoClass_FireAt_ApplyGravity, 0x6)
{
	GET(BulletTypeClass* const, pType, EAX);

	APPLYGRAVITY(pType);

	return 0x6FECD1;
}

DEFINE_HOOK_AGAIN(0x44D2AE, BuildingClass_Mission_Missile_ApplyGravity, 0x6)
DEFINE_HOOK_AGAIN(0x44D264, BuildingClass_Mission_Missile_ApplyGravity, 0x6)
DEFINE_HOOK(0x44D074, BuildingClass_Mission_Missile_ApplyGravity, 0x6)
{
	GET(WeaponTypeClass* const, pWeaponType, EBP);

	APPLYGRAVITY(pWeaponType->Projectile);

	switch (R->Origin())
	{
	case 0x44D074:
		return 0x44D07A;
		break;
	case 0x44D264:
		return 0x44D26A;
		break;
	case 0x44D2AE:
		return 0x44D2B4;
		break;
	default:
		__assume(0);
	}
}

#pragma endregion

namespace ShrapnelTemp
{
	BuildingClass* InitialTargetBuilding = nullptr;
	std::unordered_set<ObjectClass*> TargetsToIgnore;
}

DEFINE_HOOK(0x46A3D6, BulletClass_Shrapnel_Forced, 0xA)
{
	enum { Shrapnel = 0x46A40C, Skip = 0x46ADCD };

	GET(BulletClass*, pThis, EDI);

	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);
	ShrapnelTemp::InitialTargetBuilding = nullptr;
	ShrapnelTemp::TargetsToIgnore.clear();

	if (auto const pObject = pThis->GetCell()->FirstObject)
	{
		auto const rtti = pObject->WhatAmI();

		if (rtti != AbstractType::Building)
		{
			return Shrapnel;
		}
		else if (pTypeExt->Shrapnel_AffectsBuildings.Get(RulesExt::Global()->Shrapnel_AffectsBuildings))
		{
			ShrapnelTemp::InitialTargetBuilding = static_cast<BuildingClass*>(pObject);
			return Shrapnel;
		}
	}
	else if (pTypeExt->Shrapnel_AffectsGround.Get(RulesExt::Global()->Shrapnel_AffectsGround))
	{
		return Shrapnel;
	}

	return Skip;
}

DEFINE_HOOK(0x46A4FB, BulletClass_Shrapnel_Targeting, 0x6)
{
	enum { SkipObject = 0x46A8EA, Continue = 0x46A50F };

	GET(BulletClass*, pThis, EDI);
	GET(ObjectClass*, pObject, EBP);
	GET(TechnoClass*, pSource, EAX);
	GET(WeaponTypeClass*, pShrapnelWeapon, ESI);

	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);
	const bool isBuilding = pObject->WhatAmI() == AbstractType::Building;
	const bool ignorePreviouslyHit = pTypeExt->Shrapnel_IgnoreHitBuildings.Get(RulesExt::Global()->Shrapnel_IgnoreHitBuildings);

	if (isBuilding)
	{
		// Do not fire shrapnels on the building itself if bouncing off one.
		if (pObject == ShrapnelTemp::InitialTargetBuilding)
			return SkipObject;

		if (ignorePreviouslyHit && ShrapnelTemp::TargetsToIgnore.contains(pObject))
			return SkipObject;
	}

	auto const pOwner = pSource->Owner;

	if (pTypeExt->Shrapnel_UseWeaponTargeting.Get(RulesExt::Global()->Shrapnel_UseWeaponTargeting))
	{
		auto const pWeaponExt = WeaponTypeExt::Fetch(pShrapnelWeapon);
		auto const pType = pObject->GetType();

		if (!pType->LegalTarget)
			return SkipObject;

		if (!pWeaponExt->SkipWeaponPicking && !EnumFunctions::IsCellEligible(pObject->GetCell(), pWeaponExt->CanTarget, true, true))
			return SkipObject;

		auto const pWH = pShrapnelWeapon->Warhead;
		auto armorType = pType->Armor;

		if (auto const pTechno = abstract_cast<TechnoClass*, true>(pObject))
		{
			if (!pWeaponExt->SkipWeaponPicking)
			{
				if (!EnumFunctions::CanTargetHouse(pWeaponExt->CanTargetHouses, pOwner, pTechno->Owner) || !EnumFunctions::IsTechnoEligible(pTechno, pWeaponExt->CanTarget)
					|| !pWeaponExt->IsHealthInThreshold(pTechno) || !pWeaponExt->IsVeterancyInThreshold(pTechno) || !pWeaponExt->HasRequiredAttachedEffects(pTechno, pSource))
				{
					return SkipObject;
				}
			}

			auto const pShield = TechnoExt::Fetch(pTechno)->Shield.get();

			if (pShield && pShield->IsActive() && !pShield->CanBePenetrated(pWH))
				armorType = pShield->GetArmorType();
		}

		if (GeneralUtils::GetWarheadVersusArmor(pWH, armorType) == 0.0)
			return SkipObject;
	}
	else if (pOwner->IsAlliedWith(pObject))
	{
		return SkipObject;
	}

	if (isBuilding && ignorePreviouslyHit)
		ShrapnelTemp::TargetsToIgnore.insert(pObject);

	return Continue;
}

DEFINE_HOOK(0x46902C, BulletClass_Explode_Cluster, 0x6)
{
	enum { SkipGameCode = 0x469091 };

	GET(BulletClass*, pThis, ESI);
	REF_STACK(const CoordStruct, origCoords, STACK_OFFSET(0x3C, -0x30));

	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);
	const int min = pTypeExt->ClusterScatter_Min.Get();
	const int max = pTypeExt->ClusterScatter_Max.Get();
	auto coords = origCoords;
	auto& random = ScenarioClass::Instance->Random;

	for (int i = 0; i < pThis->Type->Cluster; i++)
	{
		pThis->Detonate(coords);

		if (!pThis->IsAlive)
			break;

		const int distance = random.RandomRanged(min, max);
		coords = MapClass::GetRandomCoordsNear(origCoords, distance, false);
	}

	return SkipGameCode;
}

constexpr bool CheckTrajectoryCanNotAlwaysSnap(const TrajectoryFlag flag)
{
	return flag != TrajectoryFlag::Invalid;
/*	return flag == TrajectoryFlag::Straight
		|| flag == TrajectoryFlag::Bombard
		|| flag == TrajectoryFlag::Missile
		|| flag == TrajectoryFlag::Engrave
		|| flag == TrajectoryFlag::Parabola
		|| flag == TrajectoryFlag::Tracing;*/
}

DEFINE_HOOK(0x467CCA, BulletClass_AI_TargetSnapChecks, 0x6)
{
	enum { SkipChecks = 0x467CDE };

	GET(BulletClass*, pThis, EBP);

	auto const pType = pThis->Type;

	// Do not require Airburst=no to check target snapping for Inviso / Trajectory=Straight projectiles
	if (pType->Inviso)
	{
		R->EAX(pType);
		return SkipChecks;
	}
	else if (auto const pExt = BulletAITemp::ExtData)
	{
		if (pExt->Trajectory && CheckTrajectoryCanNotAlwaysSnap(pExt->Trajectory->Flag()))
		{
			R->EAX(pType);
			return SkipChecks;
		}
	}

	return 0;
}

DEFINE_HOOK(0x468E61, BulletClass_Explode_TargetSnapChecks1, 0x6)
{
	enum { Snap = 0x468E7B, SkipChecks = 0x468FF4 };

	GET(BulletClass*, pThis, ESI);

	auto const pExt = BulletExt::Fetch(pThis);

	if (pExt->IsInstantDetonation)
		return SkipChecks;

	auto const pType = pThis->Type;

	// Do not require Airburst=no to check target snapping for Inviso / Trajectory=Straight projectiles
	if (pType->Inviso)
	{
		R->EAX(pType);
		return Snap;
	}
	else if (pType->Arcing || pType->ROT > 0)
	{
		return 0;
	}

	if (pExt->Trajectory && CheckTrajectoryCanNotAlwaysSnap(pExt->Trajectory->Flag()) && !pExt->SnappedToTarget)
	{
		R->EAX(pType);
		return Snap;
	}

	return 0;
}

DEFINE_HOOK(0x468E9F, BulletClass_Explode_TargetSnapChecks2, 0x6)
{
	enum { SkipInitialChecksOnly = 0x468EC7, SkipSetCoordinate = 0x468F23, SkipChecks = 0x468FF4 };

	GET(BulletClass*, pThis, ESI);

	auto const pExt = BulletExt::Fetch(pThis);

	if (pExt->IsInstantDetonation)
		return SkipChecks;

	auto const pType = pThis->Type;

	// Do not require EMEffect=no & Airburst=no to check target coordinate snapping for Inviso projectiles.
	if (pType->Inviso)
	{
		R->EAX(pType);
		return SkipInitialChecksOnly;
	}
	else if (pType->Arcing || pType->ROT > 0)
	{
		return 0;
	}

	// Do not force Trajectory=Straight projectiles to detonate at target coordinates under certain circumstances.
	// Fixes issues with walls etc.
	if (pExt->Trajectory && CheckTrajectoryCanNotAlwaysSnap(pExt->Trajectory->Flag()) && !pExt->SnappedToTarget)
		return SkipSetCoordinate;

	return 0;
}

DEFINE_HOOK(0x468D3F, BulletClass_ShouldExplode_AirTarget, 0x6)
{
	enum { SkipCheck = 0x468D73 };

	GET(BulletClass*, pThis, ESI);

	auto const pExt = BulletExt::Fetch(pThis);

	if (pExt->Trajectory && CheckTrajectoryCanNotAlwaysSnap(pExt->Trajectory->Flag()))
		return SkipCheck;

	return 0;
}

DEFINE_HOOK(0x4687F8, BulletClass_Unlimbo_FlakScatter, 0x6)
{
	GET(BulletClass*, pThis, EBX);
	GET_STACK(const float, mult, STACK_OFFSET(0x5C, -0x44));

	if (pThis->WeaponType)
	{
		auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);

		if (!(ScenarioClass::Instance->Random.RandomRanged(0, 100) <= pTypeExt->BallisticScatter_Chance * 100))
		{
			R->EAX(0);
			return 0;
		}

		const int defaultValue = RulesClass::Instance->BallisticScatter;
		int min = pTypeExt->BallisticScatter_Min.Get(Leptons(0));
		int max = pTypeExt->BallisticScatter_Max.Get(Leptons(defaultValue));
		int result = 0;

		if (pTypeExt->BallisticScatter_IncreaseByRange)
		{
			auto const pWeapon = pThis->WeaponType;
			const int minInMinRange = pTypeExt->BallisticScatter_Min_InMinRange.Get(Leptons(min));
			const int minInMaxRange = pTypeExt->BallisticScatter_Min_InMaxRange.Get(Leptons(min));
			const int maxInMinRange = pTypeExt->BallisticScatter_Max_InMinRange.Get(Leptons(max));
			const int maxInMaxRange = pTypeExt->BallisticScatter_Max_InMaxRange.Get(Leptons(max));
			const int minRange = pTypeExt->BallisticScatter_MinRange.Get(Leptons(pWeapon->MinimumRange));
			const int maxRange = pTypeExt->BallisticScatter_MaxRange.Get(Leptons(pWeapon->Range));
			const int deltaRange = maxRange - minRange;
			const int deltaRangeReal = static_cast<int>(mult) - minRange;
			const double rangePercent = Math::clamp((deltaRange == 0 ? 0.5 : deltaRangeReal / static_cast<double>(deltaRange)), 0, 1);
			min = minInMinRange + static_cast<int>(rangePercent * (minInMaxRange - minInMinRange));
			max = maxInMinRange + static_cast<int>(rangePercent * (maxInMaxRange - maxInMinRange));
			result = ScenarioClass::Instance->Random.RandomRanged(min, max);
		}
		else
		{
			result = static_cast<int>((mult * ScenarioClass::Instance->Random.RandomRanged(2 * min, 2 * max)) / pThis->WeaponType->Range);
		}

		R->EAX(result);
	}

	return 0;
}

// Skip a forced detonation check for Level=true projectiles that is now handled in Hooks.Obstacles.cpp.
DEFINE_JUMP(LJMP, 0x468D08, 0x468D2F);

DEFINE_HOOK(0x6FF008, TechnoClass_Fire_BeforeMoveTo, 0x8)
{
	GET(BulletClass* const, pBullet, EBX);

	const auto pBulletType = pBullet->Type;

	if (pBulletType->Arcing && !BulletTypeExt::Fetch(pBulletType)->Arcing_AllowElevationInaccuracy.Get(RulesExt::Global()->Arcing_AllowElevationInaccuracy))
	{
		REF_STACK(BulletVelocity, velocity, STACK_OFFSET(0xB0, -0x60));
		REF_STACK(const CoordStruct, crdSrc, STACK_OFFSET(0xB0, -0x6C));
		REF_STACK(const CoordStruct, crdOffset, STACK_OFFSET(0xB0, -0x1C));
		REF_STACK(const CoordStruct, fireCoords, STACK_OFFSET(0xB0, -0x6C));

		const auto crdTgt = crdOffset + fireCoords;
		BulletExt::ApplyArcingFix(pBullet, crdSrc, crdTgt, velocity);
	}

	return 0;
}

DEFINE_HOOK(0x44D46E, BuildingClass_Mission_Missile_BeforeMoveTo, 0x8)
{
	GET(BulletClass* const, pBullet, EDI);

	const auto pBulletType = pBullet->Type;

	if (pBulletType->Arcing && !BulletTypeExt::Fetch(pBulletType)->Arcing_AllowElevationInaccuracy.Get(RulesExt::Global()->Arcing_AllowElevationInaccuracy))
	{
		REF_STACK(BulletVelocity, velocity, STACK_OFFSET(0xE8, -0xD0));
		REF_STACK(const CoordStruct, crdSrc, STACK_OFFSET(0xE8, -0x8C));
		REF_STACK(const CoordStruct, crdTgt, STACK_OFFSET(0xE8, -0x4C));

		BulletExt::ApplyArcingFix(pBullet, crdSrc, crdTgt, velocity);
	}

	return 0;
}

#pragma region Parabombs

// Patch out Ares parabomb implementation.
DEFINE_PATCH(0x46867F, 0x6A, 0x00, 0x8B, 0xD9, 0x50);

// Add in our own.
static bool __fastcall ObjectClass_Unlimbo_Parachuted_Wrapper(BulletClass* pThis, void*, const CoordStruct& coords, DirType facing)
{
	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);

	if (pTypeExt->Parachuted)
		return pThis->SpawnParachuted(coords);

	return pThis->Unlimbo(coords, facing);
}

DEFINE_FUNCTION_JUMP(CALL, 0x468684, ObjectClass_Unlimbo_Parachuted_Wrapper);

// Set parachute animation on projectile.
DEFINE_HOOK(0x5F5A62, ObjectClass_SpawnParachuted_BombParachute, 0x5)
{
	enum { SkipGameCode = 0x5F5A99 };

	GET(BulletClass*, pThis, ESI);
	GET(CoordStruct*, coords, EDI);

	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);
	auto const pAnimType = pTypeExt->BombParachute.Get(RulesClass::Instance->BombParachute);
	AnimClass* pAnim = nullptr;

	if (pAnimType)
	{
		pAnim = GameCreate<AnimClass>(pAnimType, *coords);
		pAnim->Owner = pThis->Owner ? pThis->Owner->Owner : BulletExt::Fetch(pThis)->FirerHouse;
		pThis->Parachute = pAnim;
		
		if (pAnimType->ShouldUseCellDrawer)
		{
			const int schemeIndex = pAnim->Owner ? pAnim->Owner->ColorSchemeIndex : RulesExt::Global()->AnimRemapDefaultColorScheme;
			pAnim->LightConvert = ColorScheme::Array[schemeIndex]->LightConvert;
		}
	}

	R->EAX(pAnim);
	return SkipGameCode;
}

DEFINE_HOOK(0x467AB2, BulletClass_AI_Parabomb, 0x7)
{
	enum { SkipGameCode = 0x467B1A };

	GET(BulletClass*, pThis, EBP);

	if (pThis->HasParachute)
		return SkipGameCode;

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x4683F2, BulletClass_Draw_ZAdjust, 0x5)
{
	GET(BulletClass*, pThis, ESI);
	GET(const int, height, ECX);

	auto const pTypeExt = BulletTypeExt::Fetch(pThis->Type);

	R->EAX(TacticalClass::AdjustForZ(height) - pTypeExt->ZAdjust);

	return 0x4683F7;
}

// Replaces Ares' handling of Ranged=true projectiles.
DEFINE_HOOK(0x467B8E, BulletClass_AI_Ranged, 0x6)
{
	GET(BulletClass*, pThis, EBP);
	REF_STACK(CoordStruct, coordNew, STACK_OFFSET(0x1AC, -0x184));
	REF_STACK(bool, shouldExplode, STACK_OFFSET(0x1AC, -0x190));

	if (pThis->Type->Ranged)
	{
		auto const pExt = BulletExt::Fetch(pThis);
		pExt->DistanceTraveled += Game::F2I(coordNew.DistanceFrom(pThis->GetCoords()));
		int maxRange = pThis->Range;

		if (maxRange > 0 && pThis->WeaponType && pThis->Owner
			&& WeaponTypeExt::Fetch(pThis->WeaponType)->ProjectileRange_ApplyModifiers.Get(RulesExt::Global()->ProjectileRange_ApplyModifiers))
		{
			maxRange = WeaponTypeExt::GetRangeWithModifiers(pThis->WeaponType, pThis->Owner, maxRange);
		}

		shouldExplode |= pExt->DistanceTraveled >= maxRange;
	}

	pThis->SetLocation(coordNew);
	return 0;
}
