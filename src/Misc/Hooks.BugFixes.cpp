#include <AircraftTrackerClass.h>
#include <EventClass.h>
#include <HoverLocomotionClass.h>
#include <JumpjetLocomotionClass.h>
#include <TunnelLocomotionClass.h>
#include <FileFormats/HVA.h>

#include <Ext/BuildingType/Body.h>
#include <Ext/Unit/Body.h>
#include <Ext/Anim/Body.h>
#include <Ext/SWType/Body.h>
#include <Ext/WarheadType/Body.h>
#include <Ext/Cell/Body.h>
#include <Ext/Script/Body.h>
#include <Ext/TerrainType/Body.h>
#include <Ext/OverlayType/Body.h>

#include <Utilities/AresHelper.h>
#include <Utilities/AresFunctions.h>

/*
	Allow usage of TileSet of 255 and above without making NE-SW broken bridges unrepairable

	When TileSet number crosses 255 in theater INI files, the NE-SW broken bridges
	become non-repairable. The reason is that the NonMarbleMadnessTile array of size 256
	overflows when filled and affects the variables like BridgeTopRight1 and BridgeBottomLeft2
	that come after it. This patch removes the filling of the unused NonMarbleMadnessTile array
	and its references.

	Author : E1 Elite
*/
DEFINE_JUMP(LJMP, 0x545CE2, 0x545CE9) //Phobos_BugFixes_Tileset255_RemoveNonMMArrayFill
DEFINE_JUMP(LJMP, 0x546C23, 0x546C8B) //Phobos_BugFixes_Tileset255_RefNonMMArray

// Patches TechnoClass::Kill_Cargo/KillPassengers (push ESI -> push EBP)
// Fixes recursive passenger kills not being accredited
// to proper techno but to their transports
DEFINE_PATCH(0x707CF2, 0x55);

//Fix the bug that parasite will vanish if it missed its target when its previous cell is occupied.
DEFINE_HOOK(0x62AA32, ParasiteClass_TryInfect_MissBehaviorFix, 0x5)
{
	GET(const bool, isReturnSuccess, EAX);
	GET(ParasiteClass* const, pParasite, ESI);

	const auto pParasiteTechno = pParasite->Owner;

	if (isReturnSuccess || !pParasiteTechno)
		return 0;

	const auto pType = pParasiteTechno->GetTechnoType();

	if (!pType)
		return 0;

	const auto cell = MapClass::Instance.NearByLocation(pParasiteTechno->LastMapCoords, pType->SpeedType, -1,
		pType->MovementZone, false, 1, 1, false, false, false, true, CellStruct::Empty, false, false);

	if (cell != CellStruct::Empty) // Cell2Coord makes X/Y values of CoordStruct non-zero, additional checks are required
		R->AL(pParasiteTechno->Unlimbo(CellClass::Cell2Coord(cell), DirType::North));

	return 0;
}

// WWP's shit code! Wrong check.
// To avoid units dying when they are already dead.
DEFINE_HOOK(0x5F53AA, ObjectClass_ReceiveDamage_DyingFix, 0x6)
{
	enum { PostMortem = 0x5F583E, ContinueCheck = 0x5F53B0 };

	GET(const int, health, EAX);
	GET(ObjectClass*, pThis, ESI);

	if (health <= 0 || !pThis->IsAlive)
		return PostMortem;

	return ContinueCheck;
}

DEFINE_HOOK(0x4D7431, FootClass_ReceiveDamage_DyingFix, 0x5)
{
	GET(FootClass*, pThis, ESI);
	GET(const DamageState, result, EAX);

	if (result != DamageState::PostMortem && (pThis->IsSinking || (!pThis->IsAttackedByLocomotor && pThis->IsCrashing)))
		R->EAX(DamageState::PostMortem);

	return 0;
}

DEFINE_HOOK(0x737D57, UnitClass_ReceiveDamage_DyingFix, 0x7)
{
	GET(UnitClass*, pThis, ESI);
	GET(const DamageState, result, EAX);

	// Immediately release locomotor warhead's hold on a crashable unit if it dies while attacked by one.
	if (result == DamageState::NowDead && pThis->IsAttackedByLocomotor && pThis->Type->Crashable)
		pThis->IsAttackedByLocomotor = false;

	if (result != DamageState::PostMortem && pThis->DeathFrameCounter > 0)
		R->EAX(DamageState::PostMortem);

	return 0;
}

// Nov 22, 2025 - Starkku: Fixes an issue that causes preplaced aircraft placed outside visible map to be flagged as crashing even if
// there are preplaced docks, due to parsing order (preplaced aircraft go before buildings) as well as outside visible map aircraft
// being instantly elevated to FlightLevel on Unlimbo which makes it bypass a height check in FootClass::Crash().
// This fix makes preplaced aircraft immediately return from FootClass::Crash() during unlimbo process.
// Related GitHub issue: https://github.com/Phobos-developers/Phobos/issues/1958
#pragma region PrePlacedAircraftFix

namespace PrePlacedAircraftFixTemp
{
	bool SkipCrashing;
}

static bool __fastcall AircraftClass_Unlimbo_Wrapper(AircraftClass* pThis, void* _, const CoordStruct& coords, DirType facing)
{
	PrePlacedAircraftFixTemp::SkipCrashing = true;
	bool retVal = pThis->Unlimbo(coords, facing);
	PrePlacedAircraftFixTemp::SkipCrashing = false;
	return retVal;
}

DEFINE_FUNCTION_JUMP(CALL6, 0x41B39B, AircraftClass_Unlimbo_Wrapper);

DEFINE_HOOK(0x4DEBC4, FootClass_Crash_PreplacedAircraft, 0x7)
{
	enum { ReturnFromFunction = 0x4DED5B };

	if (PrePlacedAircraftFixTemp::SkipCrashing)
		return ReturnFromFunction;

	return 0;
}

#pragma endregion

// Restore DebrisMaximums logic (issue #109)
// Author: Otamaa
// Jun20,2025 Modified by: CrimRecya
DEFINE_HOOK(0x702299, TechnoClass_ReceiveDamage_Debris, 0xA)
{
	enum { SkipGameCode = 0x702572 };

	GET(TechnoClass* const, pThis, ESI);

	if (pThis->Transporter)
		return SkipGameCode;

	const auto pType = pThis->GetTechnoType();

	// Fix the debris count to be in range of Min, Max instead of Min, Max-1.
	int totalSpawnAmount = ScenarioClass::Instance->Random.RandomRanged(pType->MinDebris, pType->MaxDebris);

	if (totalSpawnAmount > 0)
	{
		const auto& debrisTypes = pType->DebrisTypes;
		const auto& debrisMaximums = pType->DebrisMaximums;

		const auto pOwner = pThis->Owner;
		auto coord = pThis->GetCoords();

		const int count = Math::min(debrisTypes.Count, debrisMaximums.Count);

		// Restore DebrisMaximums logic
		// Make DebrisTypes generate completely in accordance with DebrisMaximums,
		// without continuously looping until it exceeds totalSpawnAmount
		if (count > 0)
		{
			const auto pTypeExt = TechnoTypeExt::Fetch(pType);
			const auto& debrisMinimums = pTypeExt->DebrisMinimums;
			const bool limit = pTypeExt->DebrisTypes_Limit.Get(count > 1);
			const int minimumsMaxIndex = static_cast<int>(debrisMinimums.size()) - 1;
			int currentIndex = 0;

			while (totalSpawnAmount > 0)
			{
				const int currentMaxDebris = Math::max(1, debrisMaximums[currentIndex]);
				const int currentMinDebris = (minimumsMaxIndex >= 0) ? Math::max(0, debrisMinimums[Math::min(currentIndex, minimumsMaxIndex)]) : 0;
				int amountToSpawn = Math::min(totalSpawnAmount, ScenarioClass::Instance->Random.RandomRanged(currentMinDebris, currentMaxDebris));
				totalSpawnAmount -= amountToSpawn;

				for (; amountToSpawn > 0; --amountToSpawn)
					GameCreate<VoxelAnimClass>(debrisTypes[currentIndex], &coord, pOwner);

				if (totalSpawnAmount <= 0)
					return SkipGameCode;

				if (++currentIndex < count)
					continue;

				if (limit)
					break;

				currentIndex = 0;
			}
		}

		// Record the ownership of the animation
		// The vanilla game will consume all totalSpawnAmount when DebrisTypes exists, so there
		// will be no situation where DebrisTypes and DebrisAnims are generated simultaneously.
		// However, after fixing DebrisMinimums, according to the original judgment conditions,
		// it is possible to generate both DebrisTypes and DebrisAnims simultaneously. They all
		// need to be set up to take effect, and it doesn't seem to bring any further problems,
		// so I think this can be retained. ( 0x7023E5 / 0x702402 / 0x7024BB )
		{
			const auto& debrisAnims = pType->DebrisAnims;
			const int maxIndex = debrisAnims.Count - 1;

			if (maxIndex >= 0)
			{
				while (totalSpawnAmount > 0)
				{
					const int debrisIndex = ScenarioClass::Instance->Random.RandomRanged(0, maxIndex);
					const auto pAnim = GameCreate<AnimClass>(debrisAnims[debrisIndex], coord);
					AnimExt::SetAnimOwnerHouseKind(pAnim, pOwner, nullptr, false, true);
					totalSpawnAmount--;
				}
			}
		}

		if (count <= 0)
		{
			const auto& metallicDebrisAnims = RulesClass::Instance->MetallicDebris;
			const int maxMetallicIndex = metallicDebrisAnims.Count - 1;

			if (maxMetallicIndex >= 0)
			{
				while (totalSpawnAmount > 0)
				{
					const int debrisIndex = ScenarioClass::Instance->Random.RandomRanged(0, maxMetallicIndex);
					const auto pAnim = GameCreate<AnimClass>(metallicDebrisAnims[debrisIndex], coord);
					AnimExt::SetAnimOwnerHouseKind(pAnim, pOwner, nullptr, false, true);
					totalSpawnAmount--;
				}
			}
		}
	}

	return SkipGameCode;
}

// issue #250: Building placement hotkey not responding
// Author: Uranusian
DEFINE_JUMP(LJMP, 0x4ABBD5, 0x4ABBD5 + 7); // DisplayClass_MouseLeftRelease_HotkeyFix

DEFINE_HOOK(0x4FB2DE, HouseClass_PlaceObject_HotkeyFix, 0x6)
{
	GET(TechnoClass*, pObject, ESI);

	pObject->ClearSidebarTabObject();

	return 0;
}

// issue #290: Undeploy building into a unit plays EVA_NewRallyPointEstablished
// Author: secsome
DEFINE_HOOK(0x44377E, BuildingClass_ActiveClickWith, 0x6)
{
	GET(BuildingClass*, pThis, ESI);
	GET_STACK(CellStruct*, pCell, STACK_OFFSET(0x84, 0x8));

	if (pThis->Type->UndeploysInto)
		pThis->SetRallypoint(pCell, false);
	else if (pThis->IsUnitFactory())
		pThis->SetRallypoint(pCell, true);

	return 0x4437AD;
}

// issue #232: Naval=yes overrides WaterBound=no and prevents move orders onto Land cells
// Author: Uranusian
DEFINE_JUMP(LJMP, 0x47CA05, 0x47CA33); // CellClass_IsClearToBuild_SkipNaval

// Check WaterBound when setting rally points / undeploying instead of just Naval.
DEFINE_HOOK(0x4438B4, BuildingClass_SetRallyPoint_Naval, 0x6)
{
	enum { IsNaval = 0x4438BC, NotNaval = 0x4438C9 };

	GET(BuildingTypeClass*, pBuildingType, EAX);
	GET_STACK(const bool, playEVA, STACK_OFFSET(0xA4, 0x8));
	REF_STACK(SpeedType, spdtp, STACK_OFFSET(0xA4, -0x84));
	if (!playEVA)// assuming the hook above is the only place where it's set to false when UndeploysInto
	{
		if (const auto pInto = pBuildingType->UndeploysInto)// r u sure this is not too OP?
		{
			R->ESI(pInto->MovementZone);
			spdtp = pInto->SpeedType;
			return NotNaval;
		}
	}

	if (pBuildingType->Naval || pBuildingType->SpeedType == SpeedType::Float)
		return IsNaval;

	return NotNaval;
}

DEFINE_HOOK(0x6DAAB2, TacticalClass_DrawRallyPointLines_NoUndeployBlyat, 0x6)
{
	GET(BuildingClass*, pBld, EDI);
	if (pBld->ArchiveTarget && pBld->CurrentMission != Mission::Selling)
		return 0x6DAAC0;
	return 0x6DAD45;
}

// bugfix: DeathWeapon not properly detonates
// Author: Uranusian
DEFINE_HOOK(0x70D77F, TechnoClass_FireDeathWeapon_ProjectileFix, 0x8)
{
	GET(BulletClass*, pBullet, EBX);
	GET(CoordStruct const* const, pCoord, EAX);

	pBullet->SetLocation(*pCoord);
	pBullet->Explode(true);

	return 0x70D787;
}

// Fix the crash of TemporalTargetingMe related "stack dump starts with 0051BB7D"
// Author: secsome
DEFINE_HOOK_AGAIN(0x43FCF9, TechnoClass_AI_TemporalTargetingMe_Fix, 0x6) // BuildingClass
DEFINE_HOOK_AGAIN(0x414BDB, TechnoClass_AI_TemporalTargetingMe_Fix, 0x6) // AircraftClass
DEFINE_HOOK_AGAIN(0x736204, TechnoClass_AI_TemporalTargetingMe_Fix, 0x6) // UnitClass
DEFINE_HOOK(0x51BB6E, TechnoClass_AI_TemporalTargetingMe_Fix, 0x6) // InfantryClass
{
	GET(TechnoClass*, pThis, ESI);

	if (pThis->TemporalTargetingMe)
	{
		// Also check for vftable here to guarantee the TemporalClass not being destoryed already.
		if (VTable::Get(pThis->TemporalTargetingMe) == TemporalClass::AbsVTable)
			pThis->TemporalTargetingMe->Update();
		else // It should had being warped out, delete this object
		{
			pThis->TemporalTargetingMe = nullptr;
			pThis->Limbo();
			pThis->UnInit();
		}
	}

	return R->Origin() + 0xF;
}

// Fix the issue that AITriggerTypes do not recognize building upgrades
// Author: Uranusian
DEFINE_HOOK_AGAIN(0x41EEE3, AITriggerTypeClass_Condition_SupportPowersup, 0x7)	//AITriggerTypeClass_OwnerHouseOwns_SupportPowersup
DEFINE_HOOK(0x41EB43, AITriggerTypeClass_Condition_SupportPowersup, 0x7)		//AITriggerTypeClass_EnemyHouseOwns_SupportPowersup
{
	GET(HouseClass*, pHouse, EDX);
	GET(const int, idxBld, EBP);
	auto const pType = BuildingTypeClass::Array[idxBld];
	int count = BuildingTypeExt::GetUpgradesAmount(pType, pHouse);

	if (count == -1)
		count = pHouse->ActiveBuildingTypes.GetItemCount(idxBld);

	R->EAX(count);

	return R->Origin() + 0xC;
}

// Dehardcode the stupid Wall-Gate relationships
// Author: Uranusian
DEFINE_HOOK(0x441053, BuildingClass_Unlimbo_EWGate, 0x6)
{
	GET(BuildingTypeClass*, pThis, ECX);

	return RulesClass::Instance->EWGates.FindItemIndex(pThis) == -1 ? 0 : 0x441065;
}

DEFINE_HOOK(0x4410E1, BuildingClass_Unlimbo_NSGate, 0x6)
{
	GET(BuildingTypeClass*, pThis, ECX);

	return RulesClass::Instance->NSGates.FindItemIndex(pThis) == -1 ? 0 : 0x4410F3;
}

DEFINE_HOOK(0x480552, CellClass_AttachesToNeighbourOverlay_Gate, 0x7)
{
	GET(CellClass*, pThis, EBP);
	GET(const int, idxOverlay, EBX);
	GET_STACK(const int, state, STACK_OFFSET(0x10, 0x8));
	const bool isWall = idxOverlay != -1 && OverlayTypeClass::Array.GetItem(idxOverlay)->Wall;
	enum { Attachable = 0x480549 };

	if (isWall)
	{
		for (auto pObject = pThis->FirstObject; pObject; pObject = pObject->NextObject)
		{
			if (pObject->Health > 0)
			{
				if (const auto pBuilding = abstract_cast<BuildingClass*, true>(pObject))
				{
					const auto pBType = pBuilding->Type;
					if ((RulesClass::Instance->EWGates.FindItemIndex(pBType) != -1) && (state == 2 || state == 6))
						return Attachable;
					else if ((RulesClass::Instance->NSGates.FindItemIndex(pBType) != -1) && (state == 0 || state == 4))
						return Attachable;
				}
			}
		}
	}

	return 0;
}

DEFINE_HOOK(0x415F5C, AircraftClass_FireAt_SpeedModifiers, 0xA)
{
	GET(AircraftClass*, pThis, EDI);

	if (const auto pLocomotor = locomotion_cast<FlyLocomotionClass*>(pThis->Locomotor))
	{
		const double currentSpeed = pThis->Type->Speed * pLocomotor->CurrentSpeed *
			FootExt::GetCurrentSpeedMultiplier(pThis);
		R->EAX(static_cast<int>(currentSpeed));
	}

	return 0;
}

DEFINE_HOOK(0x4CDA78, FlyLocomotionClass_MovementAI_SpeedModifiers, 0x6)
{
	GET(FlyLocomotionClass*, pThis, ESI);

	const double currentSpeed = pThis->LinkedTo->GetTechnoType()->Speed * pThis->CurrentSpeed *
		FootExt::GetCurrentSpeedMultiplier(pThis->LinkedTo);

	R->EAX(static_cast<int>(currentSpeed));

	return 0;
}

DEFINE_HOOK(0x4CE4BF, FlyLocomotionClass_4CE4B0_SpeedModifiers, 0x6)
{
	GET(FlyLocomotionClass*, pThis, ECX);

	const double currentSpeed = pThis->LinkedTo->GetTechnoType()->Speed * pThis->CurrentSpeed *
		FootExt::GetCurrentSpeedMultiplier(pThis->LinkedTo);

	R->EAX(static_cast<int>(currentSpeed));

	return 0;
}

DEFINE_HOOK(0x54D138, JumpjetLocomotionClass_Movement_AI_SpeedModifiers, 0x6)
{
	GET(JumpjetLocomotionClass*, pThis, ESI);

	const double multiplier = FootExt::GetCurrentSpeedMultiplier(pThis->LinkedTo);
	pThis->Speed = static_cast<int>(FootExt::Fetch(pThis->LinkedTo)->JumpjetSpeed * multiplier);

	return 0;
}

DEFINE_HOOK(0x73B2A2, UnitClass_DrawObject_DrawerBlitterFix, 0x6)
{
	enum { SkipGameCode = 0x73B2C3 };

	GET(UnitClass* const, pThis, ESI);
	GET(const BlitterFlags, blitterFlags, EDI);

	R->EAX(pThis->GetDrawer()->SelectPlainBlitter(blitterFlags));

	return SkipGameCode;
}

// Set all bullet params (Bright) from weapon for nuke carrier weapon.
DEFINE_HOOK(0x44CABA, BuildingClass_Mission_Missile_BulletParams, 0x0)
{
	enum { SkipGameCode = 0x44CAF2 };

	GET(BuildingClass* const, pThis, ESI);
	GET(CellClass* const, pTarget, EAX);

	const auto pWeapon = SuperWeaponTypeClass::Array.GetItem(pThis->FiringSWType)->WeaponType;
	const auto pBullet = pWeapon ? pWeapon->Projectile->CreateBullet(pTarget, pThis, pWeapon->Damage, pWeapon->Warhead, 255, pWeapon->Bright) : nullptr;

	R->EAX(pBullet);
	R->EBX(pWeapon);
	return SkipGameCode;
}

// Set all bullet params (Bright) from weapon for nuke payload weapon.
DEFINE_HOOK(0x46B3E6, BulletClass_NukeMaker_BulletParams, 0x8)
{
	enum { SkipGameCode = 0x46B40D };

	GET_STACK(BulletClass* const, pThis, STACK_OFFSET(0x70, -0x60));
	GET_STACK(TechnoClass* const, pOwner, STACK_OFFSET(0x74, -0x50));
	GET(WeaponTypeClass* const, pWeapon, ESI);
	GET(AbstractClass* const, pTarget, EBX);

	pThis->Construct(pWeapon->Projectile, pTarget, pOwner, pWeapon->Damage, pWeapon->Warhead, pWeapon->Speed, pWeapon->Bright);

	R->EDI(pThis);
	return SkipGameCode;
}

DEFINE_HOOK(0x6FA781, TechnoClass_AI_SelfHealing_BuildingGraphics, 0x6)
{
	GET(TechnoClass*, pThis, ESI);

	if (auto const pBuilding = abstract_cast<BuildingClass*>(pThis))
	{
		pBuilding->Mark(MarkType::Change);
		pBuilding->ToggleDamagedAnims(false);
	}

	return 0;
}

// Mitigate DeploysInto vehicles getting stuck trying to deploy while using deploy AI script action
DEFINE_HOOK(0x6ED6E5, TeamClass_TMission_Deploy_DeploysInto, 0x6)
{
	GET(UnitClass*, pThis, ESI);

	// Handle searching for free space in Hunt mission handler
	pThis->ForceMission(Mission::Hunt);
	pThis->MissionStatus = 2; // Tells UnitClass::Mission_Hunt to omit certain checks.

	return 0;
}

DEFINE_HOOK(0x73EFD8, UnitClass_Mission_Hunt_DeploysInto, 0x6)
{
	enum { SkipToDeploy = 0x73F015 };

	GET(UnitClass*, pThis, ESI);

	// Skip MCV-specific & player control checks if coming from deploy script action.
	if (pThis->MissionStatus == 2)
	{
		pThis->MissionStatus = 0;
		return SkipToDeploy;
	}

	return 0;
}

// Fixes an issue in TechnoClass::Record_The_Kill that prevents vehicle kills from being recorded
// correctly if killed by damage that has owner house but no owner techno (animation warhead damage, radiation with owner etc.
// Author: Starkku
DEFINE_JUMP(LJMP, 0x7032BA, 0x7032C6);

namespace FetchBomb
{
	BombClass* pThisBomb;
}

// Fetch the BombClass context From earlier address.
DEFINE_HOOK(0x43878E, BombClass_Detonate_SetContext, 0x6)
{
	GET(BombClass*, pThis, ESI);
	REF_STACK(CoordStruct, pCoords, STACK_OFFSET(0x40, -0xC));

	FetchBomb::pThisBomb = pThis;

	if (RulesExt::Global()->IvanBombAttachToCenter)
		pCoords = pThis->Target->GetCenterCoords();

	return 0;
}

static DamageAreaResult __fastcall _BombClass_Detonate_DamageArea
(
	CoordStruct* pCoord,
	int nDamage, //Ares Manipulate the push stack here for Custom bomb
	TechnoClass* pSource,
	WarheadTypeClass* pWarhead, //Ares Manipulate the push stack here for Custom bomb
	bool AffectTiberium, //true
	HouseClass* pSourceHouse //nullptr
)
{
	auto const pThisBomb = FetchBomb::pThisBomb;
	auto const nCoord = *pCoord;
	auto const nDamageAreaResult = WarheadTypeExt::Fetch(pWarhead)->DamageAreaWithTarget
	(nCoord, nDamage, pSource, pWarhead, pWarhead->Tiberium, pThisBomb->OwnerHouse, abstract_cast<TechnoClass*>(pThisBomb->Target));
	auto const nLandType = MapClass::Instance.GetCellAt(nCoord)->LandType;

	if (auto const pAnimType = MapClass::SelectDamageAnimation(nDamage, pWarhead, nLandType, nCoord))
	{
		auto const pAnim = GameCreate<AnimClass>(pAnimType, nCoord, 0, 1, 0x2600, -15, false);

		AnimExt::SetAnimOwnerHouseKind(pAnim, pThisBomb->OwnerHouse,
			pThisBomb->Target ? pThisBomb->Target->GetOwningHouse() : nullptr, false);

		if (!pAnim->Owner)
			pAnim->Owner = pThisBomb->OwnerHouse;

		AnimExt::Fetch(pAnim)->SetInvoker(pThisBomb->Owner);
	}

	return nDamageAreaResult;
}

// skip the Explosion Anim block and clean up the context
DEFINE_HOOK(0x4387A8, BombClass_Detonate_ExplosionAnimHandled, 0x5)
{
	FetchBomb::pThisBomb = nullptr;
	return 0x438857;
}

// redirect MapClass::DamageArea call to our dll for additional functionality and checks
DEFINE_FUNCTION_JUMP(CALL, 0x4387A3, _BombClass_Detonate_DamageArea);

DEFINE_HOOK(0x6F5201, TechnoClass_DrawExtras_IvanBombImage, 0x6)
{
	GET(TechnoClass*, pThis, EBP);
	GET(CoordStruct*, pCoords, EAX);

	if (RulesExt::Global()->IvanBombAttachToCenter)
		*pCoords = pThis->GetCenterCoords();

	return 0;
}

// Oct 20, 2022 - Starkku: BibShape checks for BuildingClass::BState which needs to not be 0 (constructing) for bib to draw.
// It is possible for BState to be 1 early during construction for frame or two which can result in BibShape being drawn during buildup, which somehow depends on length of buildup.
// Trying to fix this issue at its root is problematic and most of the time causes buildup to play twice, it is simpler to simply fix the BibShape to not draw until the buildup is done
DEFINE_HOOK(0x43D874, BuildingClass_Draw_BuildupBibShape, 0x6)
{
	enum { DontDrawBib = 0x43D8EE };

	GET(BuildingClass*, pThis, ESI);

	if (!pThis->ActuallyPlacedOnMap)
		return DontDrawBib;

	return 0;
}
// Fix techno target coordinates (used for fire angle calculations, target lines etc) to take building target coordinate offsets into accord.
// This, for an example, fixes a vanilla bug where Destroyer has trouble targeting Naval Yards with its cannon weapon from certain angles.
DEFINE_HOOK(0x70BCE6, TechnoClass_GetTargetCoords_BuildingFix, 0x6)
{
	GET(TechnoClass*, pThis, ESI);
	GET(CoordStruct*, pCoords, EAX);

	if (const auto pBuilding = abstract_cast<BuildingClass*>(pThis->Target))
		*pCoords = pBuilding->GetTargetCoords();

	return 0;
}

// Fixes C4=no amphibious infantry being killed in water if Chronoshifted/Paradropped there.
DEFINE_HOOK(0x51A996, InfantryClass_PerCellProcess_KillOnImpassable, 0x5)
{
	enum { ContinueChecks = 0x51A9A0, SkipKilling = 0x51A9EB };

	GET(InfantryClass*, pThis, ESI);
	GET(const LandType, landType, EBX);

	if (landType == LandType::Rock)
		return ContinueChecks;

	if (landType == LandType::Water)
	{
		const float multiplier = GroundType::Array[static_cast<int>(landType)].Cost[static_cast<int>(pThis->Type->SpeedType)];

		if (multiplier == 0.0f)
			return ContinueChecks;
	}

	return SkipKilling;
}

// Fixes broken Upgrade logic to allow SpySat=Yes Code=Otamma / Tested DOOM3DGUY
DEFINE_HOOK(0x508F82, HouseClass_AI_CheckSpySat_IncludeUpgrades, 0x6)
{
	enum { AdvanceLoop = 0x508FF6, Continue = 0x508F91 };

	GET(BuildingClass const*, pBuilding, ECX);

	if (!pBuilding->Type->SpySat)
	{
		if (pBuilding->UpgradeLevel)
		{
			for (const auto& pUpgrade : pBuilding->Upgrades)
			{
				if (pUpgrade && pUpgrade->SpySat)
					return Continue;
			}
		}

		return AdvanceLoop;
	}

	return Continue;
}

// BuildingClass_What_Action() - Fix no attack cursor if AG=no projectile on primary
DEFINE_JUMP(LJMP, 0x447380, 0x44739E);
DEFINE_JUMP(LJMP, 0x447709, 0x447727);

// Do not display SuperAnimThree for buildings with superweapons if the recharge timer hasn't actually started at any point yet.
DEFINE_HOOK(0x44643E, BuildingClass_Place_SuperAnim, 0x6)
{
	enum { UseSuperAnimOne = 0x4464F6 };

	GET(BuildingClass*, pThis, EBP);
	GET(SuperClass*, pSuper, EAX);

	if (pSuper->RechargeTimer.StartTime == 0 && pSuper->RechargeTimer.TimeLeft == 0 && !SWTypeExt::Fetch(pSuper->Type)->SW_InitialReady)
	{
		R->ECX(pThis);
		return UseSuperAnimOne;
	}

	return 0;
}

// Do not advance SuperAnim for buildings with superweapons if the recharge timer hasn't actually started at any point yet.
DEFINE_HOOK(0x451033, BuildingClass_AnimationAI_SuperAnim, 0x6)
{
	enum { SkipSuperAnimCode = 0x451048 };

	GET(SuperClass*, pSuper, EAX);

	if (pSuper->RechargeTimer.StartTime == 0 && pSuper->RechargeTimer.TimeLeft == 0 && !SWTypeExt::Fetch(pSuper->Type)->SW_InitialReady)
		return SkipSuperAnimCode;

	return 0;
}

// Stops INI parsing for Anim/BuildingTypeClass on game startup, will only be read on scenario load later like everything else.
DEFINE_JUMP(LJMP, 0x52C9C4, 0x52CA37);

// Fixes second half of Colors list not getting retinted correctly by map triggers, superweapons etc.
DEFINE_HOOK(0x53AD85, IonStormClass_AdjustLighting_ColorSchemes, 0x5)
{
	enum { SkipGameCode = 0x53ADD6 };

	GET_STACK(const bool, tint, STACK_OFFSET(0x20, 0x8));
	GET(HashIterator*, it, ECX);
	GET(const int, red, EBP);
	GET(const int, green, EDI);
	GET(const int, blue, EBX);

	int paletteCount = 0;

	for (auto pSchemes = ColorScheme::GetPaletteSchemesFromIterator(it); pSchemes; pSchemes = ColorScheme::GetPaletteSchemesFromIterator(it))
	{
		for (int i = 1; i < pSchemes->Count; i += 2)
		{
			const auto pScheme = pSchemes->GetItem(i);
			pScheme->LightConvert->UpdateColors(red, green, blue, tint);
		}

		paletteCount++;
	}

	if (paletteCount > 0)
	{
		const int schemeCount = ColorScheme::GetNumberOfSchemes();
		Debug::Log("Recalculated %d extra palettes across %d color schemes (total: %d).\n", paletteCount, schemeCount, schemeCount * paletteCount);
	}

	return SkipGameCode;
}

// Fixes a literal edge-case in passability checks to cover cells with bridges that are not accessible when moving on the bridge and
// normally not even attempted to enter but things like MapClass::NearByLocation() can still end up trying to pick.
DEFINE_HOOK(0x4834E5, CellClass_IsClearToMove_BridgeEdges, 0x5)
{
	enum { IsNotClear = 0x48351E };

	GET(CellClass*, pThis, ESI);
	GET(const int, level, EAX);
	GET(const bool, isBridge, EBX);

	if (isBridge && pThis->ContainsBridge() && (level == -1 || level == pThis->Level + CellClass::BridgeLevels)
		&& !(pThis->Flags & CellFlags::Unknown_200))
	{
		return IsNotClear;
	}

	return 0;
}

// Fix DeployToFire not working properly for WaterBound DeploysInto buildings and not recalculating position on land if can't deploy.
DEFINE_HOOK(0x4D580B, FootClass_ApproachTarget_DeployToFire, 0x6)
{
	enum { SkipGameCode = 0x4D583F };

	GET(UnitClass*, pThis, EBX);

	R->EAX(UnitExt::CanDeployIntoBuilding(pThis, true));

	return SkipGameCode;
}

DEFINE_HOOK(0x741050, UnitClass_CanFire_DeployToFire, 0x6)
{
	enum { SkipGameCode = 0x7410B7, MustDeploy = 0x7410A8 };

	GET(UnitClass*, pThis, ESI);

	if (pThis->Type->DeployToFire && pThis->CanDeployNow() && !UnitExt::CanDeployIntoBuilding(pThis, true))
		return MustDeploy;

	return SkipGameCode;
}

// Fixed position and layer of info tip and reveal production cameo on selected building
// Author: Belonit
#pragma region DrawInfoTipAndSpiedSelection

// skip call DrawInfoTipAndSpiedSelection
// Note that Ares have the TacticalClass_DrawUnits_ParticleSystems hook at 0x6D9427
DEFINE_JUMP(LJMP, 0x6D9430, 0x6D95A1); // Tactical_RenderLayers

// Call DrawInfoTipAndSpiedSelection in new location
DEFINE_HOOK(0x6D9781, Tactical_RenderLayers_DrawInfoTipAndSpiedSelection, 0x5)
{
	GET(BuildingClass*, pBuilding, EBX);
	GET(Point2D*, pLocation, EAX);

	if (pBuilding->IsSelected && pBuilding->IsOnMap && pBuilding->WhatAmI() == AbstractType::Building)
	{
		const auto pType = pBuilding->Type;
		const int foundationHeight = pType->GetFoundationHeight(0);
		const int typeHeight = pType->Height;
		const int yOffest = (Unsorted::CellHeightInPixels * (foundationHeight + typeHeight)) >> 2;

		Point2D centeredPoint = { pLocation->X, pLocation->Y - yOffest };
		pBuilding->DrawInfoTipAndSpiedSelection(&centeredPoint, &DSurface::ViewBounds);
	}

	return 0;
}
#pragma endregion DrawInfoTipAndSpiedSelection

static bool __fastcall BuildingClass_SetOwningHouse_Wrapper(BuildingClass* pThis, void*, HouseClass* pHouse, bool announce)
{
	// Fix : Suppress capture EVA event if ConsideredVehicle=yes
	if (announce)
		announce = !pThis->IsStrange();

	const bool res = reinterpret_cast<bool(__thiscall*)(BuildingClass*, HouseClass*, bool)>(0x448260)(pThis, pHouse, announce);

	if (res)
	{
		const auto pType = pThis->Type;

		if (pType->Powered || pType->PoweredSpecial)
			reinterpret_cast<void(__thiscall*)(BuildingClass*)>(0x4549B0)(pThis);
	}

	return res;
}

DEFINE_FUNCTION_JUMP(VTABLE, 0x7E4290, BuildingClass_SetOwningHouse_Wrapper);
DEFINE_JUMP(LJMP, 0x6E0BD4, 0x6E0BFE);
DEFINE_JUMP(LJMP, 0x6E0C1D, 0x6E0C8B);//Simplify TAction 36

// Fix a glitch related to incorrect target setting for missiles
// Author: Belonit
DEFINE_HOOK(0x6B75AC, SpawnManagerClass_AI_SetDestinationForMissiles, 0x5)
{
	GET(SpawnManagerClass*, pSpawnManager, ESI);
	GET(TechnoClass*, pSpawnTechno, EDI);

	auto const pTarget = pSpawnManager->Target;

	// Oct 27, 2025 - Starkku: Restore old behaviour for building destinations to eliminate inaccuracy issues.
	// Aug 10, 2026 - Ollerus: Add a toggle since it'll affect the falling point and result in damage change.
	if (!RulesExt::Global()->MissileSpawnAttackCell || pTarget->WhatAmI() == AbstractType::Building)
	{
		pSpawnTechno->SetDestination(pTarget, true);
	}
	else
	{
		const CoordStruct coord = pSpawnManager->Target->GetCenterCoords();
		CellClass* pCellDestination = MapClass::Instance.TryGetCellAt(coord);
		pSpawnTechno->SetDestination(pCellDestination, true);
	}

	return 0x6B75BC;
}

DEFINE_HOOK(0x689EB0, ScenarioClass_ReadMap_SkipHeaderInCampaign, 0x6)
{
	return SessionClass::IsCampaign() ? 0x689FC0 : 0;
}

#pragma region save_load

//Skip incorrect load ctor call in various Load
DEFINE_JUMP(LJMP, 0x719CBC, 0x719CD8);//Teleport, notorious CLEG frozen state removal on loading game
DEFINE_JUMP(LJMP, 0x72A16A, 0x72A186);//Tunnel, not a big deal
DEFINE_JUMP(LJMP, 0x663428, 0x663445);//Rocket, not a big deal
DEFINE_JUMP(LJMP, 0x5170CE, 0x5170E0);//Hover, not a big deal
DEFINE_JUMP(LJMP, 0x65B3F7, 0x65B416);//RadSite, no effect
DEFINE_JUMP(LJMP, 0x6F4317, 0x6F43AB);
DEFINE_JUMP(LJMP, 0x6F43B5, 0x6F43C7);//Techno (AirstrikeTimer,CloakProgress,TurretRecoil,BarrelRecoil)
DEFINE_JUMP(LJMP, 0x43B694, 0x43B6C3);//Building(RepairProgress)
// Save GameModeOptions in campaign modes
DEFINE_JUMP(LJMP, 0x67E3BD, 0x67E3D3); // Save
DEFINE_JUMP(LJMP, 0x67F72E, 0x67F744); // Load

#pragma endregion save_load

// Jul 14, 2024 - Starkku: An attempt to fix an issue where the ATC->CurrentVector does not contain every air Techno in given range that increases in frequency as the range goes up.
// Real talk: I have absolutely no clue how the original function works besides doing vector looping and manipulation, as far as I can tell it never even explicitly
// clears CurrentVector but somehow it only contains applicable items afterwards anyway. It is possible this one does not achieve everything the original does functionality and/or
// performance-wise but it does work and produces results with greater accuracy than the original for large ranges.
DEFINE_HOOK(0x412B40, AircraftTrackerClass_FillCurrentVector, 0x5)
{
	enum { SkipGameCode = 0x413482 };

	GET(AircraftTrackerClass*, pThis, ECX);
	GET_STACK(CellClass*, pCell, 0x4);
	GET_STACK(int, range, 0x8);

	pThis->CurrentVector.Clear();

	if (range < 1)
		range = 1;

	auto const bounds = MapClass::Instance.MapCoordBounds;
	auto const mapCoords = pCell->MapCoords;
	const int sectorWidth = bounds.Right / 20;
	const int sectorHeight = bounds.Bottom / 20;
	const int sectorIndexXStart = Math::clamp((mapCoords.X - range) / sectorWidth, 0, 19);
	const int sectorIndexYStart = Math::clamp((mapCoords.Y - range) / sectorHeight, 0, 19);
	const int sectorIndexXEnd = Math::clamp((mapCoords.X + range) / sectorWidth, 0, 19);
	const int sectorIndexYEnd = Math::clamp((mapCoords.Y + range) / sectorHeight, 0, 19);

	for (int y = sectorIndexYStart; y <= sectorIndexYEnd; y++)
	{
		for (int x = sectorIndexXStart; x <= sectorIndexXEnd; x++)
		{
			for (auto const pTechno : pThis->TrackerVectors[y][x])
				pThis->CurrentVector.AddItem(pTechno);
		}
	}

	R->EAX(0); // The original function returns some number, hell if I know what (it is 0 most of the time though and never actually used for anything).
	return SkipGameCode;
}

// this fella was { 0, 0, 1 } before and somehow it also breaks both the light position a bit and how the lighting is applied when voxels rotate - Kerbiter
DEFINE_HOOK(0x753D86, VoxelCalcNormals_NullAdditionalVector, 0x0)
{
	REF_STACK(Vector3D<float>, secondaryLightVector, STACK_OFFSET(0xD8, -0xC0));

	if (RulesExt::Global()->UseFixedVoxelLighting)
		secondaryLightVector = { 0, 0, 0 };
	else
		secondaryLightVector = { 0, 0, 1 };

	return 0x753D9E;
}

DEFINE_HOOK(0x705D74, TechnoClass_GetRemapColour_DisguisePalette, 0x8)
{
	enum { SkipGameCode = 0x705D7C };

	GET(TechnoClass* const, pThis, ESI);

	auto pTechnoType = pThis->GetTechnoType();

	if (!pThis->IsClearlyVisibleTo(HouseClass::CurrentPlayer))
	{
		if (const auto pDisguise = TechnoTypeExt::GetTechnoType(pThis->Disguise))
			pTechnoType = pDisguise;
	}

	R->EAX(pTechnoType);

	return SkipGameCode;
}

// Fixes an edge case crash caused by temporal targeting enslaved infantry.
DEFINE_HOOK(0x71ADE4, TemporalClass_Release_SlaveTargetFix, 0x5)
{
	enum { ReturnFromFunction = 0x71AE47 };

	GET(TemporalClass* const, pThis, ESI);

	if (!pThis->Target)
		return ReturnFromFunction;

	return 0;
}

// In the following three places the distance check was hardcoded to compare with 20, 17 and 16 respectively,
// which means it didn't consider the actual speed of the unit. Now we check it and the units won't get stuck
// even at high speeds - NetsuNegi

DEFINE_HOOK(0x72958E, TunnelLocomotionClass_ProcessDigging_SlowdownDistance, 0x8)
{
	enum { KeepMoving = 0x72980F, CloseEnough = 0x7295CE };

	GET(TunnelLocomotionClass* const, pLoco, ESI);

	auto const pLinkedTo = pLoco->LinkedTo;
	auto& currLoc = pLinkedTo->Location;
	const auto coords = pLoco->Coords;
	const int distance = (int)CoordStruct { currLoc.X - coords.X, currLoc.Y - coords.Y,0 }.Magnitude();

	// Nov 27, 2024 - Starkku: The movement speed was actually also hardcoded here to 19, so the distance check made sense
	// It can now be customized globally or per TechnoType however
	auto const pTypeExt = TechnoExt::Fetch(pLinkedTo)->TypeExtData;
	auto const pType = pTypeExt->OwnerObject();
	int speed = pTypeExt->SubterraneanSpeed >= 0 ? pTypeExt->SubterraneanSpeed : RulesExt::Global()->SubterraneanSpeed;

	// Calculate speed multipliers.
	pLinkedTo->SpeedPercentage = 1.0; // Subterranean locomotor doesn't normally use this so it would be 0.0 here and cause issues.
	const int maxSpeed = pType->Speed;
	pType->Speed = speed;
	speed = pLinkedTo->GetCurrentSpeed();
	pType->Speed = maxSpeed;

	if (distance > speed)
	{
		REF_STACK(CoordStruct, newLoc, STACK_OFFSET(0x40, -0xC));
		const double angle = -Math::atan2(currLoc.Y - coords.Y, coords.X - currLoc.X);
		newLoc = currLoc + CoordStruct { int((double)speed* Math::cos(angle)), int((double)speed* Math::sin(angle)), 0 };
		return 0x7298D3;
	}
	return 0x7295CE;
}

DEFINE_HOOK(0x75BD70, WalkLocomotionClass_ProcessMoving_SlowdownDistance, 0x9)
{
	enum { KeepMoving = 0x75BF85, CloseEnough = 0x75BD79 };

	GET(FootClass* const, pLinkedTo, ECX);
	GET(int const, distance, EAX);

	return distance >= pLinkedTo->GetCurrentSpeed() ? KeepMoving : CloseEnough;
}

DEFINE_HOOK(0x5B11DD, MechLocomotionClass_ProcessMoving_SlowdownDistance, 0x9)
{
	enum { KeepMoving = 0x5B14AA, CloseEnough = 0x5B11E6 };

	GET(FootClass* const, pLinkedTo, ECX);
	GET(int const, distance, EAX);

	return distance >= pLinkedTo->GetCurrentSpeed() ? KeepMoving : CloseEnough;
}

// Skip the InfDeath=9 height check without overwriting Ares' resume address at 0x517FF9.
DEFINE_PATCH(0x518000, 0xEB); // JNE -> JMP to 0x518016

// Fixes docks not repairing docked aircraft unless they enter the dock first e.g just built ones.
// Also potential edge cases with unusual docking offsets, original had a distance check for 64 leptons which is replaced with IsInAir here.
DEFINE_HOOK(0x44985B, BuildingClass_Mission_Guard_UnitReload, 0x6)
{
	enum { AssignRepairMission = 0x449942 };

	GET(BuildingClass*, pThis, ESI);
	GET(TechnoClass*, pLink, EDI);

	if (pThis->Type->UnitReload && pLink->WhatAmI() == AbstractType::Aircraft && !pLink->IsInAir()
		&& pThis->SendCommand(RadioCommand::QueryMoving, pLink) == RadioCommand::AnswerPositive)
	{
		return AssignRepairMission;
	}

	return 0;
}

// Fix a potential edge case where aircraft gets stuck in 'sleep' (reload/repair) on dock if it gets assigned target from team mission etc.
DEFINE_HOOK(0x41915D, AircraftClass_ReceiveCommand_QueryPreparedness, 0x8)
{
	enum { CheckAmmo = 0x419169 };

	GET(AircraftClass*, pThis, ESI);

	if (pThis->Team && pThis->Team->Focus == pThis->Target && pThis->CurrentMission == Mission::Sleep)
		return CheckAmmo;

	return 0;
}

// An aircraft that dies as a member of a team is told to go idle while it is being removed from the team. If it is out of
// ammo it then tries to land, but docks can not establish radio contact with something that has no health left. They order
// it to move closer instead, upon which it asks to land again, and so on until the game crashes with a stack overflow.
DEFINE_HOOK(0x417B16, AircraftClass_EnterIdleMode_NoDockingWhenDead, 0x5)
{
	enum { SkipDocking = 0x417B34 };

	GET(AircraftClass*, pThis, ESI);

	return pThis->Health <= 0 ? SkipDocking : 0;
}

// Fix tileset parsing to not reset certain tileset indices for Lunar theater if the fix is enabled.
DEFINE_HOOK(0x546C95, IsometricTileTypeClass_ReadINI_LunarFixes, 0x6)
{
	enum { SkipGameCode = 0x546CBF };

	LEA_STACK(CCINIClass*, pINI, STACK_OFFSET(0xA10, -0x9D8));

	if (pINI->ReadBool(GameStrings::General, "ApplyLunarFixes", false))
		return SkipGameCode;

	return 0;
}

// Oct 26, 2024 - Starkku: Fixes an edge case that affects AI-owned technos where they lose ally targets instantly even if they have AttackFriendlies=yes
DEFINE_HOOK(0x6FA467, TechnoClass_AI_AttackFriendlies, 0x5)
{
	enum { SkipResetTarget = 0x6FA472 };

	GET(TechnoClass*, pThis, ESI);

	if (pThis->GetTechnoType()->AttackFriendlies
		&& pThis->Target->GetOwningHouse()->IsAlliedWith(pThis) // TODO
	)
		return SkipResetTarget;

	return 0;
}

// Nov 6, 2024: Starkku: These fix issues with follower train cars etc) indices being thrown off by preplaced vehicles not being created, having other vehicles as InitialPayload etc.
// This fix basically works by not using the global UnitClass array at all for setting the followers, only a list of preplaced units, successfully created or not.
#pragma region Follower

namespace UnitParseTemp
{
	std::vector<UnitClass*> ParsedUnits;
	bool WasCreated = false;
}

// Add vehicles successfully created to list of parsed vehicles.
DEFINE_HOOK(0x7435DE, UnitClass_ReadFromINI_Follower1, 0x6)
{
	GET(UnitClass*, pUnit, ESI);

	UnitParseTemp::ParsedUnits.push_back(pUnit);
	UnitParseTemp::WasCreated = true;

	return 0;
}

// Add vehicles that were not successfully created to list of parsed vehicles as well as to followers list.
DEFINE_HOOK(0x74364C, UnitClass_ReadFromINI_Follower2, 0x8)
{
	REF_STACK(TypeList<int>, followers, STACK_OFFSET(0xD0, -0xC0));

	if (!UnitParseTemp::WasCreated)
	{
		followers.AddItem(-1);
		UnitParseTemp::ParsedUnits.push_back(nullptr);
	}

	UnitParseTemp::WasCreated = false;

	return 0;
}

// Set followers based on parsed vehicles.
DEFINE_HOOK(0x743664, UnitClass_ReadFromINI_Follower3, 0x6)
{
	enum { SkipGameCode = 0x7436AC };

	REF_STACK(const TypeList<int>, followers, STACK_OFFSET(0xCC, -0xC0));
	auto& units = UnitParseTemp::ParsedUnits;

	for (size_t i = 0; i < units.size(); i++)
	{
		auto const pUnit = units[i];

		if (!pUnit)
			continue;

		int const followerIndex = followers[i];

		if (followerIndex < 0 || followerIndex >= static_cast<int>(units.size()))
		{
			pUnit->FollowerCar = nullptr;
		}
		else
		{
			auto const pFollower = units[followerIndex];
			pUnit->FollowerCar = pFollower;
			pFollower->IsFollowerCar = true;
		}
	}

	units.clear();

	return SkipGameCode;
}

#pragma endregion

DEFINE_PATCH(0x718275, 0x8D, 0x44, 0x24, 0x3C) // Disable Ares hook `TeleportLocomotionClass_MakeRoom`
DEFINE_HOOK(0x718279, TeleportLocomotionClass_MakeRoom, 0x5)
{
	enum { SkipGameCode = 0x7184CE };

	GET(TeleportLocomotionClass*, pLoco, EBP);
	GET(CoordStruct*, pCoords, EAX);
	REF_STACK(bool, shouldNearby, STACK_OFFSET(0x38, 0x10));
	const auto pCell = MapClass::Instance.GetCellAt(*pCoords);
	const auto pLinkedTo = pLoco->LinkedTo;
	const auto pInfantry = abstract_cast<InfantryClass*, true>(pLinkedTo);
	const auto pLinkedCell = pLinkedTo->GetCell();

	shouldNearby = false;
	R->EBX(pCell->OverlayTypeIndex);
	R->EDI(0);

	auto pObject = pCell->GetContent();

	while (pObject)
	{
		const auto pTechno = abstract_cast<TechnoClass*, true>(pObject);
		const auto absObject = pObject->WhatAmI();
		const auto pNextObject = pObject->NextObject;

		if ((!RulesExt::Global()->ChronoInfantryCrush && pInfantry && absObject != AbstractType::Infantry)
			|| pObject->IsIronCurtained()
			|| (pTechno && !TechnoExt::Fetch(pTechno)->TypeExtData->Chronoshift_Crushable))
		{
			if (pLinkedTo)
			{
				int applyDamage = pLinkedTo->GetType()->Strength;
				pLinkedTo->ReceiveDamage(&applyDamage, 0, RulesClass::Instance->C4Warhead, nullptr, true, false, nullptr);
			}
		}
		else if (pTechno && (pTechno->AbstractFlags & AbstractFlags::Foot))
		{
			if (absObject == AbstractType::Infantry && pInfantry && pObject->GetCoords() != *pCoords)
			{
				pObject = pNextObject;
				continue;
			}

			int applyDamage = pObject->GetType()->Strength;
			pObject->ReceiveDamage(&applyDamage, 0, RulesClass::Instance->C4Warhead, nullptr, true, false, nullptr);
		}
		else
		{
			if (absObject == AbstractType::Terrain)
			{
				const auto pTerrainType = static_cast<TerrainClass*>(pObject)->Type;
				const auto pTerrainTypeExt = TerrainTypeExt::Fetch(pTerrainType);

				if (pTerrainTypeExt->IsPassable.Get(pTerrainType->SpawnsTiberium ? RulesExt::Global()->Tibtree_IsPassable : RulesExt::Global()->Terrain_IsPassable))
				{
					pObject = pNextObject;
					continue;
				}
			}

			shouldNearby = true;
		}

		pObject = pNextObject;
	}

	if ((pCell->Flags & (CellFlags::BridgeHead | CellFlags::Unknown_200)) == CellFlags::BridgeHead)
		shouldNearby = true;

	R->Stack(STACK_OFFSET(0x38, -0x18), pLinkedCell);
	R->EAX(1);
	return SkipGameCode;
}

DEFINE_HOOK(0x7184CE, TeleportLocomotionClass_MakeRoom_GetMovement_CellFix, 0x7)
{
	REF_STACK(CoordStruct, coords, STACK_OFFSET(0x38, 0x4));

	R->Stack(STACK_OFFSET(0x38, -0x18), MapClass::Instance.GetCellAt(coords));
	return 0;
}

DEFINE_HOOK(0x7185DA, TeleportLocomotionClass_MakeRoom_DestFix, 0x6)
{
	enum { ReturnTrue = 0x71878F };

	GET(CellStruct*, pCellAt, EAX);

	if (*pCellAt == CellStruct::Empty)
	{
		GET(const LocomotionClass* const, pLoco, EBP);
		// cannot find location ? dont move
		pLoco->LinkedTo->ChronoDestCoords = pLoco->LinkedTo->Location;
		return ReturnTrue;
	}

	return 0;
}

#pragma region TeleportLocomotionOccupationFix

DEFINE_HOOK(0x71872C, TeleportLocomotionClass_MakeRoom_OccupationFix, 0x9)
{
	enum { SkipMarkOccupation = 0x71878F };

	GET(const LocomotionClass* const, pLoco, EBP);

	const auto pFoot = pLoco->LinkedTo;

	return (pFoot && pFoot->IsAlive && !pFoot->InLimbo && pFoot->Health > 0 && !pFoot->IsSinking) ? 0 : SkipMarkOccupation;
}

#pragma endregion

#pragma region AmphibiousHarvester

DEFINE_HOOK(0x73ED66, UnitClass_Mission_Harvest_PathfindingFix, 0x5)
{
	GET(UnitClass*, pThis, EBP);

	const auto pType = pThis->Type;

	if (!pType->Teleporter)
	{
		REF_STACK(SpeedType, speedType, STACK_OFFSET(0xA0, -0x98));
		REF_STACK(int, currentZoneType, STACK_OFFSET(0xA0, -0x94));
		REF_STACK(MovementZone, movementZone, STACK_OFFSET(0xA0, -0x90));

		speedType = pType->SpeedType;
		movementZone = pType->MovementZone;
		currentZoneType = MapClass::Instance.GetMovementZoneType(pThis->GetMapCoords(), movementZone, pThis->OnBridge);
	}

	return 0;
}

#pragma endregion

#pragma region StopEventFix

DEFINE_JUMP(LJMP, 0x4C752A, 0x4C757D); // Skip cell under bridge check

DEFINE_HOOK(0x4C75DA, EventClass_RespondToEvent_Stop, 0x6)
{
	enum { SkipGameCode = 0x4C762A };

	GET(TechnoClass* const, pTechno, ESI);

	// Check aircraft
	const auto pAircraft = abstract_cast<AircraftClass*>(pTechno);
	const bool commonAircraft = pAircraft && !pAircraft->Airstrike && !pAircraft->IsALoaner;
	const auto mission = pTechno->CurrentMission;

	// To avoid aircraft overlap by keep link if is returning or is in airport now.
	if (!commonAircraft || (mission != Mission::Sleep && mission != Mission::Guard && mission != Mission::Enter)
		|| !pAircraft->DockNowHeadingTo || (pAircraft->DockNowHeadingTo != pAircraft->GetNthLink()))
	{
		pTechno->SendToEachLink(RadioCommand::NotifyUnlink);
	}

	// To avoid technos being unable to stop in attack move mega mission
	if (pTechno->MegaMissionIsAttackMove())
		pTechno->ClearMegaMissionData();

	// Clearing the current target should still be necessary for all technos
	pTechno->SetTarget(nullptr);

	// Stop any enter action
	pTechno->QueueUpToEnter = nullptr;

	if (commonAircraft)
	{
		pAircraft->SetArchiveTarget(nullptr);

		if (pAircraft->Type->AirportBound)
		{
			// To avoid `AirportBound=yes` aircraft with ammo at low altitudes cannot correctly receive stop command and queue Mission::Guard with a `Destination`.
			if (pAircraft->Ammo)
				pTechno->SetDestination(nullptr, true);

			// To avoid `AirportBound=yes` aircraft pausing in the air and let they returning to air base immediately.
			if (!pAircraft->DockNowHeadingTo || (pAircraft->DockNowHeadingTo != pAircraft->GetNthLink())) // If the aircraft have no valid dock, try to find a new one
				pAircraft->EnterIdleMode(false, true);
		}
		else if (pAircraft->Ammo)
		{
			// To avoid `AirportBound=no` aircraft ignoring the stop task or directly return to the airport.
			if (pAircraft->Destination && CellClass::Coord2Cell(pAircraft->Destination->GetCoords()).DistanceFromSquared(pAircraft->GetMapCoords()) > 2.0) // If the aircraft is moving, find the forward cell then stop in it
				pAircraft->SetDestination(pAircraft->GetCell()->GetNeighbourCell(static_cast<FacingType>(pAircraft->PrimaryFacing.Current().GetValue<3>())), true);
		}
		else if (!pAircraft->DockNowHeadingTo || (pAircraft->DockNowHeadingTo != pAircraft->GetNthLink()))
		{
			pAircraft->EnterIdleMode(false, true);
		}
		// Otherwise landing or idling normally without answering the stop command
	}
	else
	{
		const auto pFoot = abstract_cast<FootClass*, true>(pTechno);

		// Clear archive target for foots like receive a mega mission
		if (pFoot)
			pFoot->SetArchiveTarget(nullptr);

		// Only stop when it is not under the bridge (meeting the original conditions which has been skipped)
		if (!pTechno->vt_entry_2B0() || pTechno->OnBridge || pTechno->IsInAir() || pTechno->GetCell()->SlopeIndex)
		{
			// To avoid foots stuck in Mission::Area_Guard
			if (pTechno->CurrentMission == Mission::Area_Guard && !pTechno->GetTechnoType()->DefaultToGuardArea)
				pTechno->QueueMission(Mission::Guard, true);

			// Check Jumpjets
			const auto pJumpjetLoco = pFoot ? locomotion_cast<JumpjetLocomotionClass*>(pFoot->Locomotor) : nullptr;

			// To avoid jumpjets falling into a state of standing idly by
			if (!pJumpjetLoco) // If is not jumpjet, clear the destination is enough
				pTechno->SetDestination(nullptr, true);
			else if (!pFoot->Destination) // When in attack move and have had a target, the destination will be cleaned up, enter the guard mission can prevent the jumpjets stuck in a status of standing idly by
				pTechno->QueueMission(Mission::Guard, true);
			else if (CellClass::Coord2Cell(pFoot->Destination->GetCoords()).DistanceFromSquared(pTechno->GetMapCoords()) > 2.0) // If the jumpjet is moving, find the forward cell then stop in it
				pTechno->SetDestination(pTechno->GetCell()->GetNeighbourCell(static_cast<FacingType>(pJumpjetLoco->LocomotionFacing.Current().GetValue<3>())), true);
			// Otherwise landing or idling normally without answering the stop command
		}
	}

	return SkipGameCode;
}

#pragma endregion

#pragma region UntetherFix

// Change enter to move when unlink
DEFINE_HOOK(0x6F4C50, TechnoClass_ReceiveCommand_NotifyUnlink, 0x6)
{
	GET(TechnoClass* const, pThis, ESI);
	GET_STACK(TechnoClass* const, pCall, STACK_OFFSET(0x18, 0x4));
	// If the link connection is cancelled and foot A is entering techno B, it may cause A and B to overlap
	if (!pCall->InLimbo // Has not already entered
		&& (pCall->AbstractFlags & AbstractFlags::Foot) // Is foot
		&& pCall->CurrentMission == Mission::Enter // Is entering
		&& static_cast<FootClass*>(pCall)->Destination == pThis // Is entering techno B
		&& pCall->WhatAmI() != AbstractType::Aircraft // Not aircraft
		&& pThis->GetTechnoType()->Passengers > 0) // Have passenger seats
	{
		pCall->SetDestination(pThis->GetCell(), false); // Set the destination at its feet
		pCall->QueueMission(Mission::Move, false); // Replace entering with moving
		pCall->NextMission(); // Immediately respond to the Mission::Move
	}

	return 0;
}

// Do not untether techno who have other tether link
DEFINE_HOOK(0x6F4BB3, TechnoClass_ReceiveCommand_RequestUntether, 0x7)
{
	// Place the hook after processing to prevent functions from calling each other and getting stuck in a dead loop.
	GET(TechnoClass* const, pThis, ESI);
	// The radio link capacity of some technos can be greater than 1 (like airport)
	// Here is a specific example, there may be other situations as well:
	// - Untether without check may result in `AirportBound=no` aircraft being unable to release from `IsTether` status.
	// - Specifically, all four aircraft are connected to the airport and have `RadioLink` settings, but when the first aircraft
	//   is `Unlink` from the airport, all subsequent aircraft will be stuck in `IsTether` status.
	// - This is because when both parties who are `RadioLink` to each other need to `Unlink`, they need to `Untether` first,
	//   and this requires ensuring that both parties have `IsTether` flag (0x6F4C50), otherwise `Untether` cannot be successful,
	//   which may lead to some unexpected situations.
	for (int i = 0; i < pThis->RadioLinks.Capacity; ++i)
	{
		if (const auto pLink = pThis->RadioLinks.Items[i])
		{
			if (pLink->IsTether) // If there's another tether link, reset flag to true
			{
				pThis->IsTether = true; // Ensures that other links can be properly untether afterwards
				break;
			}
		}
	}

	return 0;
}

#pragma endregion

// Fix the bug that techno in attack move will move to target if it cannot attack it
DEFINE_HOOK(0x4D77BD, FootClass_ObjectClickedAction_NoMove, 0x6)
{
	enum { ReturnFalse = 0x4D77EC, ReturnTrue = 0x4D7CC0 };

	if (PlanningNodeClass::PlanningModeActive)
		return 0;

	GET(ObjectClass*, pTarget, EBX);
	const auto pTargetTechno = abstract_cast<TechnoClass*>(pTarget);

	if (!pTargetTechno)
		return 0;

	GET(FootClass*, pThis, ESI);

	if (pThis->Owner->IsAlliedWith(pTargetTechno->Owner))
		return 0;

	if (!pThis->IsActive())
		return ReturnFalse;

	TechnoExt::ClickedApproachObject(pThis, pTarget);
	return ReturnTrue;
}

#pragma region JumpjetShadowPointFix

static Point2D* __stdcall JumpjetLoco_ILoco_Shadow_Point(ILocomotion* iloco, Point2D* pPoint)
{
	__assume(iloco != nullptr);
	const auto pLoco = static_cast<JumpjetLocomotionClass*>(iloco);
	const auto pThis = pLoco->LinkedTo;
	const auto pCell = MapClass::Instance.GetCellAt(pThis->Location);
	auto height = pThis->Location.Z - MapClass::Instance.GetCellFloorHeight(pThis->Location);
	// Vanilla GetHeight check OnBridge flag, which can not work on jumpjet
	// Here, we simulate the drawing of an airplane for altitude calculation
	if (pCell->ContainsBridge()
		&& ((pCell->Flags & CellFlags::BridgeDir) && pCell->GetNeighbourCell(FacingType::North)->ContainsBridge()
			|| !(pCell->Flags & CellFlags::BridgeDir) && pCell->GetNeighbourCell(FacingType::West)->ContainsBridge()))
	{
		height -= CellClass::BridgeHeight;
	}

	*pPoint = Point2D { 0, TacticalClass::AdjustForZ(height) };
	return pPoint;
}
DEFINE_FUNCTION_JUMP(VTABLE, 0x7ECD98, JumpjetLoco_ILoco_Shadow_Point);

#pragma endregion

#pragma region SpawnerFix

// Enable the carrier on the bridge to retrieve the aircraft normally
DEFINE_HOOK(0x4CF3F9, FlyLocomotionClass_FlightUpdate_FixFlightLevel, 0x5)
{
	enum { SkipGameCode = 0x4CF4D2 };

	GET(FlyLocomotionClass* const, pThis, EBP);

	const auto pFoot = pThis->LinkedTo;

	if (pFoot->GetMapCoords() == CellClass::Coord2Cell(pThis->MovingDestination) // Maintain height until on same cell to prevent poor visual display
		&& MapClass::Instance.GetCellAt(pFoot->Location)->ContainsBridge() // Only effective when on the bridge
		&& pThis->FlightLevel >= CellClass::BridgeHeight) // Not lower than the ground level
	{
		// Subtract the excess bridge height to allow the aircraft to return to the correct altitude
		pThis->FlightLevel -= CellClass::BridgeHeight;
	}

	return SkipGameCode;
}

// Let in air aircraft carrier ignore nearby elevated bridge check
DEFINE_HOOK(0x6FC617, TechnoClass_GetFireError_Spawner, 0x8)
{
	enum { ContinueCheck = 0x6FC61F, TemporaryCannotFire = 0x6FCD0E };

	GET(TechnoClass* const, pThis, ESI);
	GET(const bool, nearElevatedBridge, EAX);

	// In addition, the return value of the function has been changed to allow the aircraft carrier to retain the current target
	return (nearElevatedBridge && !pThis->IsInAir()) ? TemporaryCannotFire : ContinueCheck;
}

#pragma endregion

#pragma region TurretRecoilReadFix

// Skip incorrect copy, why do copy like this?
DEFINE_JUMP(LJMP, 0x715326, 0x715333); // TechnoTypeClass::LoadFromINI
// Then EDI is BarrelAnimData now, not incorrect TurretAnimData

#pragma endregion

#pragma region TeamCloseRangeFix

static int __fastcall Check2DDistanceInsteadOf3D(ObjectClass* pSource, void* _, AbstractClass* pTarget)
{
	// At present, it seems that aircraft use their own mapcoords and the team destination's mapcoords to check.
	// During the previous test, it was found that if the aircraft uses this and needs to return to the airport
	// with the script first, it will interrupt the remaining tasks for unknown reasons - CrimRecya
	return (pSource->IsInAir() && pSource->WhatAmI() != AbstractType::Aircraft) // Jumpjets or sth in the air
		? (pSource->DistanceFrom(pTarget) * 2) // 2D distance (2x is the bonus to units in the air)
		: pSource->DistanceFrom3D(pTarget); // 3D distance (vanilla)
}
DEFINE_FUNCTION_JUMP(CALL, 0x6EBCC9, Check2DDistanceInsteadOf3D);

#pragma endregion

// This shouldn't be here
// Author: tyuah8
DEFINE_HOOK_AGAIN(0x4AF94D, EndPiggyback_PowerOn, 0x7) // Drive
DEFINE_HOOK_AGAIN(0x54DADC, EndPiggyback_PowerOn, 0x5) // Jumpjet
DEFINE_HOOK_AGAIN(0x69F05D, EndPiggyback_PowerOn, 0x7) // Ship
DEFINE_HOOK(0x719F17, EndPiggyback_PowerOn, 0x5) // Teleport
{
	auto* iloco = R->Origin() == 0x719F17 ? R->ECX<ILocomotion*>() : R->EAX<ILocomotion*>();
	__assume(iloco != nullptr);
	const auto pLinkedTo = static_cast<LocomotionClass*>(iloco)->LinkedTo;
	if (!pLinkedTo->Deactivated && !pLinkedTo->IsUnderEMP())
		iloco->Power_On();
	else
		iloco->Power_Off();
	return 0;
}

// Suppress Ares' swizzle warning
static size_t __fastcall HexStr2Int_replacement(const char* str)
{
	// Fake a pointer to trick Ares
	return std::hash<std::string_view>{}(str) & 0xFFFFFF;
}

DEFINE_FUNCTION_JUMP(CALL, 0x6E8305, HexStr2Int_replacement); // TaskForce
DEFINE_FUNCTION_JUMP(CALL, 0x6E5FA6, HexStr2Int_replacement); // TagType

#define Hook_AIPlayerLogFix(addr, mode, size, reg1, reg2) \
DEFINE_HOOK(addr, ##mode##_AIPlayerLogFix, size) \
{ \
	GET(HouseClass*, pHouse, reg1); \
	if (!pHouse->IsControlledByHuman()) \
		R->reg2(L"Computer"); \
	return 0; \
}

// Fix the bug that computer's record may cannot log normally.
Hook_AIPlayerLogFix(0x49B83B, Sub_49B7E0, 0x6, ESI, EDI)
Hook_AIPlayerLogFix(0x46DAFA, Sub_46DA70, 0x5, EDI, EBX)
Hook_AIPlayerLogFix(0x5C9927, Sub_5C98A0, 0x5, EDI, EBX)

#undef Hook_AIPlayerLogFix

#pragma region Sensors

DEFINE_HOOK(0x4DE839, FootClass_AddSensorsAt_Record, 0x6)
{
	GET(FootClass*, pThis, ESI);
	LEA_STACK(CellStruct*, cell, STACK_OFFSET(0x34, 0x4));
	const auto pExt = FootExt::Fetch(pThis);
	pExt->LastSensorsMapCoords = *cell;

	return 0;
}

DEFINE_HOOK(0x4D8606, FootClass_UpdatePosition_Sensors, 0x6)
{
	enum { SkipGameCode = 0x4D8627 };

	GET(FootClass*, pThis, ESI);
	const auto pExt = FootExt::Fetch(pThis);
	const auto currentCell = pThis->GetMapCoords();

	if (pExt->LastSensorsMapCoords != currentCell)
	{
		pThis->RemoveSensorsAt(pExt->LastSensorsMapCoords);
		pThis->AddSensorsAt(currentCell);
	}

	return SkipGameCode;
}

DEFINE_HOOK(0x4DB36C, FootClass_Limbo_RemoveSensors, 0x5)
{
	enum { SkipGameCode = 0x4DB37C };

	GET(FootClass*, pThis, EDI);
	const auto pExt = FootExt::Fetch(pThis);

	pThis->RemoveSensorsAt(pExt->LastSensorsMapCoords);

	return SkipGameCode;
}

DEFINE_HOOK(0x4DBEE7, FootClass_SetOwningHouse_RemoveSensors, 0x6)
{
	enum { SkipGameCode = 0x4DBF01 };

	GET(FootClass*, pThis, ESI);
	const auto pExt = FootExt::Fetch(pThis);

	pThis->RemoveSensorsAt(pExt->LastSensorsMapCoords);

	return SkipGameCode;
}

// Bugfix: Jumpjet detect cloaked objects beneath
DEFINE_HOOK(0x54C036, JumpjetLocomotionClass_State3_UpdateSensors, 0x7)
{
	GET(FootClass* const, pLinkedTo, ECX);
	GET(CellStruct const, currentCell, EAX);

	// Copied from FootClass::UpdatePosition
	if (pLinkedTo->GetTechnoType()->SensorsSight)
	{
		const auto pExt = FootExt::Fetch(pLinkedTo);
		CellStruct const lastCell = pExt->LastSensorsMapCoords;

		if (lastCell != currentCell)
		{
			pLinkedTo->RemoveSensorsAt(lastCell);
			pLinkedTo->AddSensorsAt(currentCell);
		}
	}
	// Something more may be missing

	return 0;
}

DEFINE_HOOK(0x54D06F, JumpjetLocomotionClass_ProcessCrashing_RemoveSensors, 0x5)
{
	GET(FootClass*, pLinkedTo, EAX);

	if (pLinkedTo->GetTechnoType()->SensorsSight)
	{
		const auto pExt = FootExt::Fetch(pLinkedTo);
		pLinkedTo->RemoveSensorsAt(pExt->LastSensorsMapCoords);
	}

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x688F8C, ScenarioClass_ScanPlaceUnit_CheckMovement, 0x5)
{
	enum { NotUsableArea = 0x688FB9 };

	GET(TechnoClass*, pTechno, EBX);
	LEA_STACK(CoordStruct*, pCoords, STACK_OFFSET(0x6C, -0x30));

	const auto absType = pTechno->WhatAmI();

	if (absType == BuildingClass::AbsID)
		return 0;

	const auto pCell = MapClass::Instance.GetCellAt(*pCoords);
	const auto pTechnoType = pTechno->GetTechnoType();

	return pCell->IsClearToMove(pTechnoType->SpeedType, absType == InfantryClass::AbsID, false, -1, pTechnoType->MovementZone, -1, 1) ? 0 : NotUsableArea;
}

DEFINE_HOOK(0x68927B, ScenarioClass_ScanPlaceUnit_CheckMovement2, 0x5)
{
	enum { NotUsableArea = 0x689295 };

	GET(TechnoClass*, pTechno, EDI);
	LEA_STACK(CoordStruct*, pCoords, STACK_OFFSET(0x6C, -0xC));

	const auto absType = pTechno->WhatAmI();

	if (absType == BuildingClass::AbsID)
		return 0;

	const auto pCell = MapClass::Instance.GetCellAt(*pCoords);
	const auto pTechnoType = pTechno->GetTechnoType();

	return pCell->IsClearToMove(pTechnoType->SpeedType, absType == InfantryClass::AbsID, false, -1, pTechnoType->MovementZone, -1, 1) ? 0 : NotUsableArea;
}

DEFINE_HOOK(0x446BF4, BuildingClass_Place_FreeUnit_NearByLocation, 0x6)
{
	enum { SkipGameCode = 0x446CD2 };

	GET(BuildingClass*, pThis, EBP);
	GET(UnitClass*, pFreeUnit, EDI);
	LEA_STACK(CellStruct*, outBuffer, STACK_OFFSET(0x68, -0x4C));
	const auto mapCoords = CellClass::Coord2Cell(pThis->Location);
	const auto pType = pFreeUnit->Type;
	const auto movementZone = pType->MovementZone;
	const auto currentZone = MapClass::Instance.GetMovementZoneType(mapCoords, movementZone, false);

	R->EAX(MapClass::Instance.NearByLocation(*outBuffer, mapCoords, pType->SpeedType, currentZone, movementZone, false, 1, 1, true, true, false, false, CellStruct::Empty, false, false));
	return SkipGameCode;
}

DEFINE_HOOK(0x446D42, BuildingClass_Place_FreeUnit_NearByLocation2, 0x6)
{
	enum { SkipGameCode = 0x446E15 };

	GET(BuildingClass*, pThis, EBP);
	GET(UnitClass*, pFreeUnit, EDI);
	LEA_STACK(CellStruct*, outBuffer, STACK_OFFSET(0x68, -0x4C));
	const auto mapCoords = CellClass::Coord2Cell(pThis->Location);
	const auto pType = pFreeUnit->Type;
	const auto movementZone = pType->MovementZone;
	const auto currentZone = MapClass::Instance.GetMovementZoneType(mapCoords, movementZone, false);

	R->EAX(MapClass::Instance.NearByLocation(*outBuffer, mapCoords, pType->SpeedType, currentZone, movementZone, false, 1, 1, false, true, false, false, CellStruct::Empty, false, false));
	return SkipGameCode;
}

DEFINE_HOOK(0x449462, BuildingClass_IsCellOccupied_UndeploysInto, 0x6)
{
	enum { PlacingCheck = 0x449493, SkipGameCode = 0x449487 };

	GET(BuildingClass*, pThis, ECX);

	// Placing check, only newly generated buildings in this mission
	if (pThis->CurrentMission == Mission::None)
		return PlacingCheck;

	// Undeploying check
	GET(BuildingTypeClass*, pType, EAX);
	LEA_STACK(CellStruct*, pDest, 0x4);
	const auto pCell = MapClass::Instance.GetCellAt(*pDest);
	const auto pUndeploysInto = pType->UndeploysInto;

	R->AL(pCell->IsClearToMove(pUndeploysInto->SpeedType, false, false, -1, pUndeploysInto->MovementZone, -1, 1));
	return SkipGameCode;
}

DEFINE_HOOK(0x73AE70, UnitClass_UpdatePosition_Bridge, 0x5)
{
	enum { CantMoveHere = 0x73AEB4 };

	GET(UnitClass*, pThis, EBP);

	return pThis->OnBridge && GroundType::Array[static_cast<int>(LandType::Road)].Cost[static_cast<int>(pThis->Type->SpeedType)] == 0.0f ? CantMoveHere : 0;
}

#pragma region XSurfaceFix

// Fix a crash at 0x7BAEA1 when trying to access a point outside of surface bounds.
class XSurfaceFake final : public XSurface
{
	int _GetPixel(Point2D const& point) const;
};

int XSurfaceFake::_GetPixel(Point2D const& point) const
{
	int color = 0;

	Point2D finalPoint = point;
	if (finalPoint.X > Width || finalPoint.Y > Height)
		finalPoint = Point2D::Empty;

	void* pointer = ((Surface*)this)->Lock(finalPoint.X, finalPoint.Y);
	if (pointer != nullptr)
	{
		if (BytesPerPixel == 2)
			color = *static_cast<unsigned short*>(pointer);
		else
			color = *static_cast<unsigned char*>(pointer);
		((Surface*)this)->Unlock();
	}
	return color;
}

DEFINE_FUNCTION_JUMP(CALL, 0x4A3E8A, XSurfaceFake::_GetPixel)
DEFINE_FUNCTION_JUMP(CALL, 0x4A3EB7, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(CALL, 0x4A3F7C, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(CALL, 0x642213, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(CALL, 0x6423D6, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(VTABLE, 0x7E2098, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(VTABLE, 0x7E212C, XSurfaceFake::_GetPixel);
DEFINE_FUNCTION_JUMP(VTABLE, 0x7E85FC, XSurfaceFake::_GetPixel);

#pragma endregion

#pragma region PointerExpired

// Fixed incorrect process in PointerExpired.
// Add checks for bRemoved.
DEFINE_HOOK(0x7077FD, TechnoClass_PointerExpired_SpawnOwnerFix, 0x6)
{
	GET_STACK(const bool, removed, STACK_OFFSET(0x20, 0x8));
	// Skip the reset for SpawnOwner if !removed.
	return removed ? 0 : 0x707803;
}

DEFINE_HOOK(0x468503, BulletClass_PointerExpired_OwnerFix, 0x6)
{
	GET_STACK(const bool, removed, STACK_OFFSET(0x1C, 0x8));
	// Skip the reset for Owner if !removed.
	return removed ? 0 : 0x468509;
}

DEFINE_HOOK(0x44E910, BuildingClass_PointerExpired_C4ExpFix, 0x6)
{
	GET_STACK(const bool, removed, STACK_OFFSET(0xC, 0x8));
	// Skip the reset for C4AppliedBy if !removed.
	return removed ? 0 : 0x44E916;
}

DEFINE_HOOK(0x75F635, WaveClass_PointerExpired_TargetFix, 0x6)
{
	GET_STACK(const bool, removed, STACK_OFFSET(0x0, 0x10));
	// Skip the reset of WaveClass::Target if !removed.
	return removed ? 0 : 0x75F643;
}

DEFINE_HOOK(0x725961, AbstractClass_AnnouncePointerExpired_BombList, 0x6)
{
	GET(const bool, removed, EDI);
	// Skip the call of BombListClass::PointerExpired if !removed.
	return removed ? 0 : 0x72596C;
}

// Changed the bRemoved arg in AbstractClass::AnnounceExpiredPointer calling.
// It should be false in most case.
namespace Disappear
{
	bool removed = false;
}

DEFINE_HOOK_AGAIN(0x6FCD95, SetDisappearContext, 0x6); // TechnoClass_PreUninit
DEFINE_HOOK(0x5F57A9, SetDisappearContext, 0x6) // ObjectClass_ReceiveDamage_NowDead
{
	Disappear::removed = true;
	return 0;
}

DEFINE_HOOK(0x5F530B, ObjectClass_Disappear_AnnounceExpiredPointer, 0x6)
{
	GET(ObjectClass*, pThis, ESI);
	GET_STACK(const bool, removed, STACK_OFFSET(0x8, 0x4));
	R->ECX(pThis);
	// Do not working for buildings for now, because it will break some vanilla building tracking.
	// Hoping someone could investigate thoroughly and enable it for buildings.
	R->EDX(((pThis->AbstractFlags & AbstractFlags::Foot) != AbstractFlags::None) ? Disappear::removed : removed);
	Disappear::removed = false;
	return 0x5F5311;
}

// I think no one wants to see wild pointers caused by WW's negligence
DEFINE_HOOK(0x4D9A1B, FootClass_PointerExpired_RemoveDestination, 0x6)
{
	GET_STACK(const bool, removed, STACK_OFFSET(0x1C, 0x8));

	if (removed)
		return 0x4D9ABD;

	R->BL(true);
	return 0x4D9A25;
}

namespace RemoveSpawneeHelper
{
	bool removed = false;
}

DEFINE_HOOK(0x707B23, TechnoClass_PointerExpired_RemoveSpawnee, 0x6)
{
	GET(SpawnManagerClass*, pSpawnManager, ECX);
	GET(AbstractClass*, pRemove, EBP);
	GET_STACK(const bool, removed, STACK_OFFSET(0x20, 0x8));

	RemoveSpawneeHelper::removed = removed;
	pSpawnManager->UnlinkPointer(pRemove);
	RemoveSpawneeHelper::removed = false;

	return 0x707B29;
}

DEFINE_HOOK(0x6B7CE4, SpawnManagerClass_UnlinkPointer_RemoveSpawnee, 0x6)
{
	return RemoveSpawneeHelper::removed ? 0x6B7CF4 : 0;
}

#pragma endregion

// IsSonic wave drawing uses fixed-size arrays accessed with index that is determined based on factors like wave lifetime,
// distance of pixel from start coords etc. The result is that at certain distance invalid memory is being accessed leading to crashes.
// Easiest solution to this is simply clamping the final color index so that no memory beyond the size 14 color data buffer in WaveClass
// is being accessed with it. Last index of color data is uninitialized, changing that or trying to access it just results in glitchy behaviour
// so the cutoff is at 12 here instead of 13.
DEFINE_HOOK(0x75EE49, WaveClass_DrawSonic_CrashFix, 0x7)
{
	GET(const int, colorIndex, EAX);

	if (colorIndex > 12)
		R->EAX(12);

	return 0;
}

// IsSonic wave drawing reads each pixel's source color up to 3 pixels ahead in the wave direction (ColorData indices
// 10-12 hold 3 times the direction step), so the drawing loops must stay 3 pixels inside the clip rectangle. The loops
// used when the ZBuffer does not wrap keep this margin, but the ones used when it wraps only keep 2 pixels, so a wave
// near the top edge of the screen can read above the surface buffer and crash. Magnetron drawing has the same 2 pixel
// margin, which is correct there as it clamps the color index to 9. Patch the wrapping loops to use 3 pixels as well.

// Wrapping ZBuffer, top-down loop: row top/bottom, column right/left.
DEFINE_PATCH(0x75FD24, 0x03); // lea edx, [eax+3]
DEFINE_PATCH(0x75FD33, 0xFD); // lea edx, [eax+ecx-3]
DEFINE_PATCH(0x75FD54, 0xFD); // lea edx, [ecx+edx-3]
DEFINE_PATCH(0x75FD78, 0x03); // lea edi, [ecx+3]
// Wrapping ZBuffer, bottom-up loop: row top/bottom, column right/left.
DEFINE_PATCH(0x760035, 0x03); // lea ebp, [edx+3]
DEFINE_PATCH(0x760044, 0xFD); // lea edx, [edx+ebp-3]
DEFINE_PATCH(0x760069, 0xFD); // lea edx, [ecx+edx-3]
DEFINE_PATCH(0x76007C, 0x03); // add ecx, 3

// The wave polygon rasterizer only handles polygons that are monotone in Y: it allocates its span buffer for maxY - minY
// rows and then appends one row per downward edge pixel while walking each side from the top vertex to the bottom one.
// When a non-magnetron wave's firer is horizontally at the same position as its target, WaveClass::Draw_NonMagnetic
// divides by the zero distance and all four side points collapse to the map origin. The polygon then folds back on itself,
// the walk goes down the same edge twice and writes past the end of the span buffer, crashing or corrupting the heap.
// Skip rasterizing such polygons. The span buffer stays null, so the caller does not draw the wave for that frame.
DEFINE_HOOK(0x63F080, WaveClass_RasterizePolygon_NonMonotoneFix, 0x5)
{
	enum { ReturnFromFunction = 0x63F2D9 };

	GET(const int*, pPolygon, ECX); // { int Count; Point2D* Points; }

	const int count = pPolygon[0];
	const auto pPoints = reinterpret_cast<const Point2D*>(pPolygon[1]);

	if (count < 3)
		return 0;

	int minY = pPoints[0].Y;
	int maxY = pPoints[0].Y;
	long long totalDown = 0;

	for (int i = 0; i < count; ++i)
	{
		const int y = pPoints[i].Y;
		const int nextY = pPoints[(i + 1) % count].Y;

		minY = Math::min(minY, y);
		maxY = Math::max(maxY, y);

		if (nextY > y)
			totalDown += nextY - y;
	}

	// Each side covers maxY - minY rows exactly once only if the polygon is monotone in Y.
	if (totalDown == static_cast<long long>(maxY) - minY)
		return 0;

	return ReturnFromFunction;
}

// WW used SetDesired here, causing the barrel drawn incorrectly.
DEFINE_HOOK(0x6F6DEE, TechnoClass_Unlimbo_BarrelFacingBugFix, 0x7)
{
	enum { SkipGameCode = 0x6F6DFA };

	GET(DirStruct*, pDir, ECX);
	GET(TechnoClass*, pThis, ESI);

	pThis->BarrelFacing.SetCurrent(*pDir);

	return SkipGameCode;
}

namespace BulletDrawVoxelTemp
{
	ConvertClass* Convert = nullptr;
}

DEFINE_HOOK(0x46B19B, BulletClass_DrawVoxel_GetLightConvert, 0x6)
{
	GET(BulletClass*, pThis, EAX);

	const auto pType = pThis->Type;

	if (pType->AnimPalette)
	{
		BulletDrawVoxelTemp::Convert = FileSystem::ANIM_PAL;
	}
	else if (pType->FirersPalette)
	{
		const int inheritColor = pThis->InheritedColor;
		const int colorIndex = inheritColor == -1 ? HouseClass::CurrentPlayer->ColorSchemeIndex : inheritColor;
		BulletDrawVoxelTemp::Convert = ColorScheme::Array.Items[colorIndex]->LightConvert;
	}

	return 0;
}

DEFINE_HOOK(0x46B212, BulletClass_DrawVoxel_SetLightConvert, 0x6)
{
	enum { SkipGameCode = 0x46B218 };

	const auto pConvert = BulletDrawVoxelTemp::Convert;

	if (!pConvert)
		return 0;

	R->ECX(pConvert);
	return SkipGameCode;
}

DEFINE_HOOK(0x46B23C, BulletClass_DrawVoxel_SetLightConvert2, 0x6)
{
	enum { SkipGameCode = 0x46B242 };

	const auto pConvert = BulletDrawVoxelTemp::Convert;

	if (!pConvert)
		return 0;

	BulletDrawVoxelTemp::Convert = nullptr;
	R->ECX(pConvert);
	return SkipGameCode;
}

#pragma region StructureFindingFix

// These functions should consider reachablity.
DEFINE_HOOK(0x4DFC39, FootClass_FindBioReactor_CheckValid, 0x6)
{
	enum { SkipGameCode = 0x4DFC3F };

	GET(FootClass*, pThis, ESI);
	GET(BuildingClass*, pBuilding, EDI);

	const auto pBuildingType = pBuilding->Type;
	const auto RulesExt = RulesExt::Global();

	if (TechnoTypeExt::Fetch(pBuildingType)->NoQueueUpToEnter.Get(
		RulesExt->NoQueueUpToEnter_Buildings.Get(RulesExt->NoQueueUpToEnter)))
	{
		if (pBuildingType->Grinding)
			return SkipGameCode;

		const auto pTunnel = AresHelper::CanUseAres
			? AresFunctions::GetTunnel(reinterpret_cast<void*>(pBuildingType->align_E24), pBuilding->Owner) : nullptr;

		if (pTunnel)
			return SkipGameCode;
	}

	return pThis->IsInSameZoneAs(pBuilding) ? 0 : SkipGameCode;
}

DEFINE_HOOK(0x4DFED2, FootClass_FindGarrisonStructure_CheckValid, 0x6)
{
	GET(FootClass*, pThis, ESI);
	GET(BuildingClass*, pBuilding, EBX);

	return pThis->IsInSameZoneAs(pBuilding) ? 0 : R->Origin() + 0x6;
}

DEFINE_HOOK(0x4E0024, FootClass_FindTankBunker_CheckValid, 0x8)
{
	GET(FootClass*, pThis, EDI);
	GET(BuildingClass*, pBuilding, ESI);

	return pThis->IsInSameZoneAs(pBuilding) ? 0 : R->Origin() + 0x8;
}

DEFINE_HOOK(0x4DFD92, FootClass_FindBattleBunker_CheckValid, 0x8)
{
	GET(FootClass*, pThis, ESI);
	GET(BuildingClass*, pBuilding, EBX);

	return pThis->IsInSameZoneAs(pBuilding) ? 0 : R->Origin() + 0x8;
}

DEFINE_HOOK(0x4DFB28, FootClass_FindGrinder_CheckValid, 0x8)
{
	enum { SkipGameCode = 0x4DFB30 };

	GET(FootClass*, pThis, ESI);
	GET(BuildingClass*, pBuilding, EBX);

	const auto pBuildingType = pBuilding->Type;
	const auto RulesExt = RulesExt::Global();

	if (TechnoTypeExt::Fetch(pBuildingType)->NoQueueUpToEnter.Get(
		RulesExt->NoQueueUpToEnter_Buildings.Get(RulesExt->NoQueueUpToEnter)))
	{
		if (pBuildingType->Passengers > 0)
			return SkipGameCode;

		const auto pTunnel = AresHelper::CanUseAres
			? AresFunctions::GetTunnel(reinterpret_cast<void*>(pBuildingType->align_E24), pBuilding->Owner) : nullptr;

		if (pTunnel)
			return SkipGameCode;
	}

	return pThis->IsInSameZoneAs(pBuilding) ? 0 : SkipGameCode;
}

#pragma endregion

DEFINE_HOOK_AGAIN(0x73A1D3, FootClass_UpdatePosition_EnterGrinderSound, 0x6)// UnitClass
DEFINE_HOOK(0x5198C3, FootClass_UpdatePosition_EnterGrinderSound, 0x6)// InfantryClass
{
	GET(BuildingClass*, pGrinder, EBX);
	const int enterSound = pGrinder->Type->EnterGrinderSound;

	if (enterSound >= 0)
	{
		R->ECX(enterSound);
		return R->Origin() + 0x6;
	}

	return 0;
}

DEFINE_HOOK(0x73A2D2, UnitClass_UpdatePosition_EnterBioReactor, 0x5)
{
	GET(BuildingClass*, pBuilding, EBX);
	GET(UnitClass*, pThis, EBP);

	const auto pBuildingType = pBuilding->Type;

	if (pBuildingType->UnitAbsorb)
	{
		pThis->Transporter = pBuilding;
		const int enterSound = pBuildingType->EnterBioReactorSound;
		VocClass::PlayAt((enterSound >= 0 ? enterSound : RulesClass::Instance->EnterBioReactorSound), pThis->GetCoords(), 0);
		pThis->Absorbed = true;
	}

	return 0;
}

DEFINE_HOOK(0x51A304, InfantryClass_UpdatePosition_EnterBioReactor, 0x6)
{
	enum { SkipGameCode = 0x51A30A };

	GET(BuildingClass*, pReactor, EDI);
	GET(InfantryClass*, pThis, ESI);

	pThis->Transporter = pReactor;
	const int enterSound = pReactor->Type->EnterBioReactorSound;

	if (enterSound >= 0)
	{
		R->ECX(enterSound);
		return SkipGameCode;
	}

	return 0;
}

DEFINE_HOOK(0x442F9B, BuildingClass_DestroyedByC4_LeaveBioReactor, 0x6)
{
	GET(FootClass*, pFoot, ESI);
	pFoot->Transporter = nullptr;
	return 0;
}

DEFINE_HOOK(0x44A541, BuildingClass_Mission_Selling_LeaveBioReactor, 0x7)
{
	GET(FootClass*, pFoot, ESI);
	pFoot->Transporter = nullptr;
	return 0;
}

DEFINE_HOOK(0x44DBCF, BuildingClass_Mission_Unload_LeaveBioReactor, 0x6)
{
	enum { SkipGameCode = 0x44DBD5 };

	GET(BuildingClass*, pReactor, EBP);
	GET(FootClass*, pFoot, ESI);

	pFoot->Transporter = nullptr;
	const int leaveSound = pReactor->Type->LeaveBioReactorSound;

	if (leaveSound >= 0)
	{
		R->ECX(leaveSound);
		return SkipGameCode;
	}

	return 0;
}

DEFINE_HOOK(0x51A298, InfantryClass_UpdatePosition_EnterBuilding_CheckSize, 0x6)
{
	enum { CannotEnter = 0x51A4BF };

	GET(InfantryClass*, pThis, ESI);
	GET(BuildingClass*, pDestination, EDI);
	// Compared to `Vehicle entering building` / `Infantry entering vehicle` / `Vehicle entering vehicle`,
	// `Infantry entering building` lacks the judgment of this
	return (pThis->SendCommand(RadioCommand::QueryCanEnter, pDestination) == RadioCommand::AnswerPositive) ? 0 : CannotEnter;
}

DEFINE_HOOK(0x710352, FootClass_ImbueLocomotor_FixSomething, 0x7)
{
	GET(FootClass*, pTarget, ESI);

	if (const auto pUnit = abstract_cast<UnitClass*>(pTarget))
		pUnit->Unloading = false;

	pTarget->Mark(MarkType::Up);
	pTarget->OnBridge = false;
	return 0;
}

#pragma region Unit Shadow Fix

DEFINE_HOOK_AGAIN(0x73C43F, UnitClass_DrawAsVXL_Shadow_IsLocomotorFix, 0x6)
DEFINE_HOOK(0x73C41B, UnitClass_DrawAsVXL_Shadow_IsLocomotorFix, 0x5)
{
	GET(UnitClass*, pThis, EBP);

	if (pThis->IsAttackedByLocomotor)
		return R->Origin() == 0x73C41B ? 0x73C431 : 0x73C459;

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x737E2A, UnitClass_ReceiveDamage_Sinkable_BridgeOrHeight, 0x6)
{
	enum { Explode = 0x737E63 };

	GET(UnitClass*, pThis, ESI);

	if (pThis->OnBridge)
		return Explode;

	auto const pLoco = pThis->Locomotor.GetInterfacePtr();
	const bool isHover = pLoco && locomotion_cast<HoverLocomotionClass*>(pLoco);
	const bool isHeldInAir = isHover ? pThis->IsAttackedByLocomotor : pThis->GetHeight() > 0;

	return isHeldInAir ? Explode : 0;
}

// These hooks cause invisible barrier in multiplayer games, when a tank destroyed in tank bunker, and then the bunker has been sold
//namespace RemoveCellContentTemp
//{
//	bool CheckBeforeUnmark = false;
//}
//
//DEFINE_HOOK(0x737F74, UnitClass_ReceiveDamage_NowDead_MarkUp, 0x6)
//{
//	enum { SkipGameCode = 0x737F80 };
//
//	GET(UnitClass*, pThis, ESI);
//
//	RemoveCellContentTemp::CheckBeforeUnmark = true;
//	pThis->Mark(MarkType::Up);
//	RemoveCellContentTemp::CheckBeforeUnmark = false;
//
//	return SkipGameCode;
//}
//
//DEFINE_HOOK(0x47EAF7, CellClass_RemoveContent_BeforeUnmarkOccupationBits, 0x7)
//{
//	enum { ContinueCheck = 0x47EAFE, DontUnmark = 0x47EB8F };
//
//	GET(CellClass*, pCell, EDI);
//	GET_STACK(bool, onBridge, STACK_OFFSET(0x14, 0x8));
//
//	if (RemoveCellContentTemp::CheckBeforeUnmark && (onBridge ? pCell->AltObject : pCell->FirstObject))
//		return DontUnmark;
//
//	GET(ObjectClass*, pContent, ESI);
//	R->EAX(pContent->WhatAmI());
//	return ContinueCheck;
//}

DEFINE_HOOK(0x481778, CellClass_ScatterContent_Scatter, 0x6)
{
	enum { NextTechno = 0x4817D9 };

	GET(TechnoClass*, pTechno, ESI);

	if (!pTechno)
		return NextTechno;

	GET(const CoordStruct*, pCoords, EBP);
	GET_STACK(const bool, ignoreMission, STACK_OFFSET(0x2C, 0x8));
	GET_STACK(const bool, ignoreDestination, STACK_OFFSET(0x2C, 0xC));

	if (ignoreDestination || pTechno->HasAbility(Ability::Scatter)
		|| (pTechno->Owner->IsControlledByHuman()
			? RulesClass::Instance->PlayerScatter
			: pTechno->Owner->IQLevel2 >= RulesClass::Instance->Scatter))
	{
		pTechno->Scatter(*pCoords, ignoreMission, ignoreDestination);
	}

	return NextTechno;
}

#pragma region ElectricAssultFix

namespace ElectricAssultTemp
{
	WeaponTypeClass* WeaponType;
}

DEFINE_HOOK_AGAIN(0x4D5102, FootClass_ElectricAssultFix_SetWeaponType, 0x6)	// Mission_Guard
DEFINE_HOOK(0x4D6F66, FootClass_ElectricAssultFix_SetWeaponType, 0x6)		// Mission_AreaGuard
{
	GET(WeaponTypeClass*, Secondary, ECX);

	ElectricAssultTemp::WeaponType = Secondary;
	return 0;
}

DEFINE_HOOK_AGAIN(0x4D5184, FootClass_ElectricAssultFix2, 0x7)	// Mission_Guard
DEFINE_HOOK(0x4D6FE1, FootClass_ElectricAssultFix2, 0x7)		// Mission_AreaGuard
{
	enum
	{
		SkipGuard = 0x4D51AE, ContinueGuard = 0x4D5198,
		SkipAreaGuard = 0x4D7001, ContinueAreaGuard = 0x4D6FF5
	};

	GET(FootClass*, pThis, ESI);
	GET(BuildingClass*, pBuilding, EDI);

	const auto pWeapon = ElectricAssultTemp::WeaponType;
	const bool InGuard = (R->Origin() == 0x4D5184);

	if (pBuilding->Owner->IsAlliedWith(pThis->Owner)
		&& GeneralUtils::GetWarheadVersusArmor(pWeapon->Warhead, pBuilding, pBuilding->Type) != 0.0)
	{
		return InGuard ? SkipGuard : SkipAreaGuard;
	}

	return InGuard ? ContinueGuard : ContinueAreaGuard;
}

#pragma endregion

DEFINE_HOOK(0x489416, MapClass_DamageArea_AirDamageSelfFix, 0x6)
{
	enum { NextTechno = 0x489547 };

	GET(TechnoClass*, pAirTechno, EBX);
	GET_BASE(TechnoClass*, pSourceTechno, 0x8);

	if (pAirTechno != pSourceTechno)
		return 0;

	if (pSourceTechno->GetTechnoType()->DamageSelf)
		return 0;

	GET_BASE(WarheadTypeClass*, pWarhead, 0xC);

	if (WarheadTypeExt::Fetch(pWarhead)->AllowDamageOnSelf.Get(RulesExt::Global()->AllowDamageOnSelf))
		return 0;

	return NextTechno;
}

#pragma region DamageAreaItemsFix

// Obviously, it is unreasonable for a large-scale damage like a nuke to only cause damage to units
// located on or under the bridge that are in the same position as the damage center point
namespace DamageAreaTemp
{
	const CellClass* CheckingCell = nullptr;
	bool CheckingCellAlt = false;
	bool AircraftTrackerChecked = false;
}

DEFINE_HOOK(0x489286, MapClass_DamageArea_BeforeAll, 0x6)
{
	DamageAreaTemp::AircraftTrackerChecked = false;
	return 0;
}

DEFINE_HOOK(0x4893C3, MapClass_DamageArea_DamageAir, 0x6)
{
	DamageAreaTemp::AircraftTrackerChecked = true;
	return 0;
}

// Skip useless alt check, so it will only start checking from the cell's FirstObject
// Note: Ares hook at 0x489562(0x6) and return 0
DEFINE_JUMP(LJMP, 0x489568, 0x489592);

DEFINE_HOOK(0x4896BF, DamageArea_DamageItemsFix1, 0x6)
{
	enum { CheckNextCell = 0x4899BE, CheckThisObject = 0x4896DD };

	GET(const CellClass* const, pCell, EBX);

	DamageAreaTemp::CheckingCell = pCell;
	auto pObject = pCell->FirstObject;

	if (pObject)
	{
		R->ESI(pObject);
		return CheckThisObject;
	}

	pObject = pCell->AltObject;

	if (!pObject)
		return CheckNextCell;

	DamageAreaTemp::CheckingCellAlt = true;

	R->ESI(pObject);
	return CheckThisObject;
}

DEFINE_HOOK(0x4899B3, DamageArea_DamageItemsFix2, 0x5)
{
	enum { CheckNextCell = 0x4899BE, CheckThisObject = 0x4896DD };

	GET(const ObjectClass*, pObject, ESI);

	pObject = pObject->NextObject;

	if (pObject)
	{
		R->ESI(pObject);
		return CheckThisObject;
	}

	if (DamageAreaTemp::CheckingCellAlt)
	{
		DamageAreaTemp::CheckingCellAlt = false;
		return CheckNextCell;
	}

	pObject = DamageAreaTemp::CheckingCell->AltObject;

	if (!pObject)
		return CheckNextCell;

	DamageAreaTemp::CheckingCellAlt = true;

	R->ESI(pObject);
	return CheckThisObject;
}

DEFINE_HOOK(0x489BDB, DamageArea_RockerItemsFix1, 0x6)
{
	enum { SkipGameCode = 0x489C29 };

	GET(const short, cellX, ESI);
	GET(const short, cellY, EBX);

	const auto pCell = MapClass::Instance.GetCellAt(CellStruct { cellX, cellY });
	DamageAreaTemp::CheckingCell = pCell;
	auto pObject = pCell->FirstObject;

	if (pObject)
	{
		R->EAX(pObject);
		return SkipGameCode;
	}

	pObject = pCell->AltObject;

	if (pObject)
		DamageAreaTemp::CheckingCellAlt = true;

	R->EAX(pObject);
	return SkipGameCode;
}

DEFINE_HOOK(0x489E47, DamageArea_RockerItemsFix2, 0x6)
{
	GET(const ObjectClass*, pObject, EDI);

	if (pObject)
		return 0;

	if (DamageAreaTemp::CheckingCellAlt)
	{
		DamageAreaTemp::CheckingCellAlt = false;
		return 0;
	}

	pObject = DamageAreaTemp::CheckingCell->AltObject;

	if (pObject)
		DamageAreaTemp::CheckingCellAlt = true;

	R->EDI(pObject);
	return 0;
}

// https://github.com/Phobos-developers/Phobos/pull/2146
DEFINE_HOOK(0x489710, MapClass_DamageArea_LowAirFix, 0x7)
{
	enum { GoNextObject = 0x4899B3 };

	if (DamageAreaTemp::AircraftTrackerChecked) // have we checked AircraftTracker ?
	{
		GET(ObjectClass*, pObject, ESI);
		const auto pTechno = abstract_cast<TechnoClass*, true>(pObject);

		if (pTechno && pTechno->GetLastFlightMapCoords() != CellStruct::Empty) // this means it is in AircraftTracker
			return GoNextObject;
	}

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x71A7BC, TemporalClass_Update_DistCheck, 0x6)
{
	enum { SkipGameCode = 0x71A82C };

	GET(TemporalClass*, pThis, ESI);
	GET(TechnoClass*, pTarget, ECX);

	// Vanilla check is incorrect for buildingtargets
	R->EAX(pThis->Owner->DistanceFrom(pTarget));
	return SkipGameCode;
}

DEFINE_HOOK(0x71B151, TemporalClass_Fire_ReleaseTargetTarget, 0x6)
{
	GET(TechnoClass*, pTarget, ECX);

	if (pTarget->LocomotorTarget)
		pTarget->ReleaseLocomotor(true);

	const auto pTargetType = pTarget->GetTechnoType();

	if (pTargetType->OpenTopped)
	{
		for (auto pPassenger = pTarget->Passengers.GetFirstPassenger(); pPassenger; pPassenger = abstract_cast<FootClass*>(pPassenger->NextObject))
		{
			const auto pTemporal = pPassenger->TemporalImUsing;

			if (pTemporal && pTemporal->Target)
				pTemporal->LetGo();
		}
	}

	return 0;
}

// Jul 5, 2025 - Starkku: Fixes Vertical=true projectiles for AircraftTypes (also makes sure parabombs work correctly)
DEFINE_HOOK(0x415F25, AircraftClass_FireAt_Vertical, 0x6)
{
	enum { SkipGameCode = 0x41631F };

	GET(BulletClass*, pBullet, ESI);

	if (pBullet->HasParachute || (pBullet->Type->Vertical && BulletTypeExt::Fetch(pBullet->Type)->Vertical_AircraftFix.Get(RulesExt::Global()->Vertical_AircraftFix)))
		return SkipGameCode;

	return 0;
}

DEFINE_HOOK(0x6FED2F, TechnoClass_FireAt_VerticalInitialFacing, 0x6)
{
	enum { Continue = 0x6FED39, SkipGameCode = 0x6FED8F };

	GET(BulletTypeClass*, pBulletType, EAX);

	if (BulletTypeExt::Fetch(pBulletType)->VerticalInitialFacing.Get(pBulletType->Voxel || pBulletType->Vertical))
		return Continue;

	return SkipGameCode;
}

#pragma region InfantryDeployFireWeaponFix

/*
DEFINE_HOOK(0x70E126, TechnoClass_GetDeployWeapon_InfantryDeployFireWeapon, 0x6)
{
	GET(TechnoClass*, pThis, ESI);

	if (const auto pInfantry = abstract_cast<InfantryClass*, true>(pThis))
	{
		const int deployFireWeapon = pInfantry->Type->DeployFireWeapon;

		R->EAX(deployFireWeapon == -1 ? pInfantry->SelectWeapon(pInfantry->Target) : deployFireWeapon);
	}
	else
	{
		R->EAX(pThis->IsNotSprayAttack());
	}

	return 0x70E12C;
}
*/

static WeaponStruct* __fastcall InfantryClass__GetDeployWeapon_Wrapper(InfantryClass* pThis)
{
	const int deployFireWeapon = pThis->Type->DeployFireWeapon;
	const int weaponIndex = deployFireWeapon == -1 ? pThis->SelectWeapon(pThis->Target) : deployFireWeapon;

	return pThis->GetWeapon(weaponIndex);
}

DEFINE_FUNCTION_JUMP(VTABLE, 0x7EB448, InfantryClass__GetDeployWeapon_Wrapper)

DEFINE_HOOK(0x521417, InfantryClass_AIDeployment_DeployWeapon, 0x6)
{
	enum { SkipFire = 0x521443, CannotFire = 0x521478 };

	GET(InfantryClass*, pThis, ESI);

	const auto pTarget = pThis->Target;
	const int deployFireWeapon = pThis->Type->DeployFireWeapon;
	const int weaponIndex = deployFireWeapon == -1 ? pThis->SelectWeapon(pTarget) : deployFireWeapon;

	if (pThis->GetFireError(pTarget, weaponIndex, true) == FireError::OK)
	{
		pThis->Fire(pTarget, weaponIndex);
		return SkipFire;
	}

	return CannotFire;
}

DEFINE_HOOK(0x6F7666, TechnoClass_TriggersCellInset_DeployWeapon, 0x8)
{
	enum { SkipGameCode = 0x6F7776, ContinueIn = 0x6F7688 };

	GET(TechnoClass*, pThis, ESI);
	int weaponIdx;

	if (const auto pInfantry = abstract_cast<InfantryClass*, true>(pThis))
	{
		GET_STACK(AbstractClass*, pTarget, STACK_OFFSET(0x28, 0x4));

		const int deployWeaponIdx = pInfantry->Type->DeployFireWeapon;
		weaponIdx = deployWeaponIdx >= 0 ? deployWeaponIdx : pThis->SelectWeapon(pTarget);
	}
	else
	{
		weaponIdx = pThis->IsNotSprayAttack();
	}

	const auto deployWeaponStruct = pThis->GetWeapon(weaponIdx);
	const auto deployWeaponType = deployWeaponStruct ? deployWeaponStruct->WeaponType : nullptr;

	if (!deployWeaponType || !deployWeaponType->AreaFire)
		return SkipGameCode;

	R->EAX(deployWeaponType->Warhead);
	return ContinueIn;
}

#pragma endregion

DEFINE_JUMP(LJMP, 0x6FBC0B, 0x6FBC80) // TechnoClass::UpdateCloak

#pragma region BuildingUnloadFix

DEFINE_HOOK(0x458180, BuildingClass_RemoveOccupants_CheckWhenNoPlaceToUnload, 0x9)
{
	enum { SkipGameCode = 0x458189, UnloadAsSell = 0x458148 };

	GET(BuildingClass* const, pThis, ESI);
	GET_STACK(const DWORD, retnAddr, STACK_OFFSET(0x3C, 0x0));

	// If it is called from Mission_Unload, then skip execution if there is not enough space
	// Remain unchanged in other cases like dead when receive damage or neutral ones get red
	if (retnAddr != 0x44D8A1)
	{
		pThis->KillOccupants(nullptr);
		pThis->Mark(MarkType::Change); // Force redraw if occupant status changes.
	}
	else
	{
		pThis->SetTarget(nullptr);
	}

	return SkipGameCode;
}

// Force redraw if occupant status changes - code path where they are not killed.
DEFINE_HOOK(0x458060, BuildingClass_ClearOccupants_Redraw, 0x5)
{
	GET(BuildingClass*, pThis, ESI);

	pThis->Mark(MarkType::Change);

	return 0;
}

DEFINE_PATCH(0x501504, 0x01); // HouseClass::All_To_Hunt
DEFINE_PATCH(0x6DF77A, 0x01); // TActionClass::Execute

#pragma endregion

#pragma region WhatActionObjectFix

// canEnter and ignoreForce should come before GetFireError().
DEFINE_JUMP(LJMP, 0x70054D, 0x70056C)

namespace WhatActionObjectTemp
{
	bool Skip = false;
}

DEFINE_HOOK(0x700536, TechnoClass_WhatAction_Object_AllowAttack, 0x6)
{
	enum { CanAttack = 0x70055D, Continue = 0x700548 };

	GET_STACK(const bool, canEnter, STACK_OFFSET(0x1C, 0x4));
	GET_STACK(const bool, ignoreForce, STACK_OFFSET(0x1C, 0x8));

	if (canEnter || ignoreForce)
		return CanAttack;

	GET(TechnoClass*, pThis, ESI);
	GET(ObjectClass*, pObject, EDI);
	GET_STACK(const int, weaponIndex, STACK_OFFSET(0x1C, -0x8));

	WhatActionObjectTemp::Skip = true;
	R->EAX(pThis->GetFireError(pObject, weaponIndex, true));
	WhatActionObjectTemp::Skip = false;

	return Continue;
}

DEFINE_HOOK(0x6FC8F5, TechnoClass_CanFire_SkipROF, 0x6)
{
	return WhatActionObjectTemp::Skip ? 0x6FC981 : 0;
}

#pragma endregion

#pragma region AStarFix

// Path queue nodes buffer doubled

// AStarClass::CTOR

// 42A74F: 68 04 00 04 00
// For `new` to use (sizeof(Node*) == 4)
DEFINE_PATCH(0x42A752, 0x08);
// push 40004h ((65536 + 1) * 4) -> push 80004h ((131072 + 1) * 4)

// 42A760: C7 47 04 00 00 01 00
// Set the total amount of valid nodes
DEFINE_PATCH(0x42A765, 0x02);
// mov dword ptr [edi+4], 10000h (65536) -> mov dword ptr [edi+4], 20000h (131072)

// 42A7E0: 68 04 00 10 00
// For `new` to use (sizeof(Node) == 16)
DEFINE_PATCH(0x42A7E3, 0x20);
// push 100004h ((65536 + 1) * 16) -> push 200004h ((131072 + 1) * 16)

// 42A7F7: BA 00 00 01 00
// Set the loops count of initialization
DEFINE_PATCH(0x42A7FA, 0x02);
// mov edx, 10000h (65536) -> mov edx, 20000h (131072)

// 42A80A: 89 98 00 00 10 00
// Set new Count offset
DEFINE_PATCH(0x42A80E, 0x20);
// mov [eax+100000h], ebx -> mov [eax+200000h], ebx

// 42A840: 89 98 00 00 10 00
// Set new Count offset
DEFINE_PATCH(0x42A844, 0x20);
// mov [eax+100000h], ebx -> mov [eax+200000h], ebx

// AStarClass::CleanUp

// 42A5C3: 89 B2 00 00 10 00
// Set new Count offset
DEFINE_PATCH(0x42A5C7, 0x20);
// mov [edx+100000h], esi -> mov [edx+200000h], esi

// AStarClass::CreatePathNode

// 42A466: 8B 90 00 00 10 00
// Set new Count offset
DEFINE_PATCH(0x42A46A, 0x20);
// mov edx, [eax+100000h] -> mov edx, [eax+200000h]

// 42A479: 89 90 00 00 10 00
// Set new Count offset
DEFINE_PATCH(0x42A47D, 0x20);
// mov [eax+100000h], edx -> mov [eax+200000h], edx


// Replace sign-extend to zero-extend

// AStarClass::FindHierarchicalPath

// 42C34A: 0F BF 1C 70
// To avoid incorrect negative int index
DEFINE_PATCH(0x42C34B, 0xB7);
// movsx ebx, word ptr [eax+esi*2] -> movzx ebx, word ptr [eax+esi*2]

// 42C36A: 0F BF 04 70
// To avoid incorrect negative int index
DEFINE_PATCH(0x42C36B, 0xB7);
// movsx eax, word ptr [eax+esi*2] -> movzx eax, word ptr [eax+esi*2]

// 429E9A: 0F BF 08
// To avoid incorrect negative int index
DEFINE_PATCH(0x429E9B, 0xB7);
// movsx ecx, word ptr [eax] -> movzx ecx, word ptr [eax]

#pragma endregion

#pragma region FixPlanningNodeConnect

// Restore the original three pop to prevent stack imbalance
static void NAKED _PlanningNodeClass_UpdateHoverNode_FixCheckValidity_RET()
{
	POP_REG(EDI);
	POP_REG(EBP);
	POP_REG(EBX);
	JMP(0x638F2A);
}
DEFINE_HOOK(0x638F1E, PlanningNodeClass_UpdateHoverNode_FixCheckValidity, 0x5)
{
	// Newly added checks to prevent not in-time updates
	return PlanningNodeClass::PlanningModeActive ? (int)_PlanningNodeClass_UpdateHoverNode_FixCheckValidity_RET : 0;
}

DEFINE_HOOK(0x638F70, PlanningNodeClass_UpdateHoverNode_SkipDuplicateLog, 0x8)
{
	enum { SkipLogString = 0x638F81 };

	GET(const PlanningNodeClass* const, pCurrentNode, ESI);

	const auto& pHoveringNode = Make_Global<const PlanningNodeClass* const>(0xAC4CCC);

	// Only output logs when they are not the same, to avoid outputting every frame
	return (pCurrentNode != pHoveringNode) ? 0 : SkipLogString;
}

#pragma endregion

#pragma region JumpjetSetDestFix

// Fix JJ infantries stop incorrectly when assigned a target out of range.
DEFINE_HOOK(0x51AB5C, InfantryClass_SetDestination_JJInfFix, 0x6)
{
	enum { FuncRet = 0x51B1D7 };

	GET(InfantryClass* const, pThis, EBP);
	GET(AbstractClass* const, pDest, EBX);

	if (!pDest && pThis->Type->BalloonHover && pThis->Destination && pThis->Target)
	{
		if (auto const pJumpjetLoco = locomotion_cast<JumpjetLocomotionClass*>(pThis->Locomotor))
		{
			if (pThis->IsCloseEnoughToAttack(pThis->Target))
				pThis->StopMoving();

			pThis->ForceMission(Mission::Attack);
			return FuncRet;
		}
	}

	return 0;
}

// Fix JJ vehicles can not stop correctly when assigned a target in range.
DEFINE_HOOK(0x741A66, UnitClass_SetDestination_JJVehFix, 0x5)
{
	GET(UnitClass* const, pThis, EBP);

	auto const pJumpjetLoco = locomotion_cast<JumpjetLocomotionClass*>(pThis->Locomotor);

	if (pJumpjetLoco && pThis->IsCloseEnoughToAttack(pThis->Target))
		pThis->StopMoving();

	return 0;
}

#pragma endregion

DEFINE_JUMP(LJMP, 0x4896B2, 0x4896BF) // No need this shit

DEFINE_HOOK(0x480EF6, CellClass_DamageWall_BecomUntargetable, 0x6)
{
	GET(CellClass*, pThis, EDI);

	pThis->BecomeUntargetable();

	return 0;
}

DEFINE_HOOK_AGAIN(0x480952, Sub_480630_BecomUntargetable, 0xA)
DEFINE_HOOK_AGAIN(0x48092B, Sub_480630_BecomUntargetable, 0xA)
DEFINE_HOOK_AGAIN(0x4808FF, Sub_480630_BecomUntargetable, 0xA)
DEFINE_HOOK_AGAIN(0x4808D8, Sub_480630_BecomUntargetable, 0xA)
DEFINE_HOOK(0x4808A9, Sub_480630_BecomUntargetable, 0xA)
{
	GET(CellClass*, pCell, ESI);

	pCell->BecomeUntargetable();

	if (R->Origin() == 0x4808A9)
		pCell->WallOwnerIndex = -1;

	return 0;
}

DEFINE_HOOK(0x5194EF, InfantryClass_DrawIt_DrawShadow, 0x5)
{
	enum { SkipDraw = 0x51958A };
	GET(InfantryClass*, pThis, EBP);
	return pThis->CloakState != CloakState::Uncloaked ? SkipDraw : 0;
}

#pragma region Locomotor=Fly shadow fix

DEFINE_HOOK(0x4146EA, AircraftClass_DrawIt_SkipShadowPoint, 0x7)
{
	enum { SkipGameCode = 0x4146F1 };

	GET(Point2D*, pBuffer, ECX);

	*pBuffer = Point2D::Empty;
	R->EAX(pBuffer);
	return SkipGameCode;
}

DEFINE_JUMP(LJMP, 0x41476F, 0x4147F9)
DEFINE_JUMP(LJMP, 0x4148A5, 0x4148B1)

// Redirect FlyLocomotionClass::Shadow_Point to LocomotionClass::Shadow_Point
DEFINE_JUMP(VTABLE, 0x7E8A24, 0x55A8C0)

#pragma endregion

// Fix the issue that the jumpjet vehicles cannot stop correctly after going berserk
DEFINE_HOOK(0x74431F, UnitClass_ReadyToNextMission_HuntCheck, 0x6)
{
	GET(UnitClass*, pThis, ESI);
	return pThis->GetCurrentMission() != Mission::Hunt ? 0 : 0x744329;
}

#pragma region InfBlockTreeFix

DEFINE_HOOK(0x52182A, InfantryClass_MarkAllOccupationBits_SetOwnerIdx, 0x6)
{
	GET(CellClass*, pCell, ESI);
	CellExt::Fetch(pCell)->InfantryCount++;
	return 0;
}

DEFINE_HOOK(0x5218C2, InfantryClass_UnmarkAllOccupationBits_ResetOwnerIdx, 0x6)
{
	enum { Reset = 0x5218CC, NoReset = 0x5218D3 };

	GET(CellClass*, pCell, ESI);
	GET(const DWORD, newFlag, ECX);

	pCell->OccupationFlags = newFlag;
	const auto pExt = CellExt::Fetch(pCell);
	pExt->InfantryCount--;

	// Vanilla check only the flag to decide if the InfantryOwnerIndex should be reset.
	// But the tree take one of the flag bit. So if a infantry walk through a cell with a tree, the InfantryOwnerIndex won't be reset.
	return (newFlag & 0x1C) == 0 || pExt->InfantryCount == 0 ? Reset : NoReset;
}

#pragma endregion

// Vanilla won't swizzle owner house of Particle System when loading, which was fine before
// But now it might trigger a crash since DamageAllies/Enemies/OwnerMultiplier will check its house
// Fix it at here for now. If we extend ParticleSystemClass in the future this should be moved to there
DEFINE_HOOK(0x62FFBB, ParticleSystemClass_Load_OwnerHouse, 0x8)
{
	GET(ParticleSystemClass*, pThis, EDI);

	SWIZZLE(pThis->OwnerHouse);

	return 0;
}

#pragma region LATimeFix

// Skip the LATime set code in wrong place.
DEFINE_JUMP(LJMP, 0x44227E, 0x4422C1);

// Set the LATime when the building is actually damaged.
DEFINE_HOOK(0x44242A, BuildingClass_ReceiveDamage_SetLATime, 0x8)
{
	GET(BuildingClass* const, pThis, ESI);
	GET(const DamageState, state, EAX);
	GET(TechnoClass*, pAttacker, EBP);
	GET_STACK(HouseClass*, pAttackerHouse, STACK_OFFSET(0x9C, 0x1C));

	auto const pFromHouse = pAttacker ? pAttacker->GetOwningHouse() : pAttackerHouse;

	if (pFromHouse
		&& state != DamageState::Unaffected
		&& !pThis->IsStrange()
		&& !pThis->Owner->IsAlliedWith(pFromHouse))
	{
		auto const pOwner = pThis->Owner;
		pOwner->LATime = Unsorted::CurrentFrame;
		pOwner->LAEnemy = pFromHouse->ArrayIndex;

		if (pAttacker)
			pThis->BaseIsAttacked(pAttacker);
	}

	return 0;
}

#pragma endregion

DEFINE_HOOK(0x54CC9C, JumpjetLocomotionClass_ProcessCrashing_DropFix, 0x5)
{
	enum { SkipGameCode = 0x54CDC3, SkipGameCode2 = 0x54CFB7 };

	GET(ObjectClass* const, pObject, ESI);
	GET(JumpjetLocomotionClass*, pLoco, EDI);
	const auto pLinkedTo = pLoco->LinkedTo;
	bool fallOnSomething = false;

	for (NextObject object(pObject); object; ++object)
	{
		if (*object == pLinkedTo)
			continue;

		const auto whatAmObject = object->WhatAmI();

		if (whatAmObject == UnitClass::AbsID || whatAmObject == BuildingClass::AbsID || whatAmObject == AircraftClass::AbsID)
		{
			fallOnSomething = true;
			continue;
		}

		if (whatAmObject == InfantryClass::AbsID)
		{
			const auto pInfantry = static_cast<InfantryClass*>(*object);

			VocClass::PlayAt(object->GetType()->CrushSound, object->Location);

			if (const auto pManipulater = pLinkedTo->BeingManipulatedBy)
				pInfantry->RegisterDestruction(pManipulater);
			else if (const auto pSourceHouse = pLinkedTo->ChronoWarpedByHouse)
				pInfantry->RegisterKill(pSourceHouse);
			else
				pInfantry->RegisterDestruction(pLinkedTo);

			pInfantry->Mark(MarkType::Up);
			pInfantry->Limbo();
			pInfantry->UnInit();
			continue;
		}

		if (whatAmObject == TerrainClass::AbsID)
		{
			const auto pTerrain = static_cast<TerrainClass*>(*object);

			if (pTerrain->Type->Immune)
				continue;
		}

		if (const auto pManipulater = pLinkedTo->BeingManipulatedBy)
			object->ReceiveDamage(&object->Health, 0, RulesClass::Instance->CrushWarhead, pManipulater, true, false, pManipulater->Owner);
		else if (const auto pSourceHouse = pLinkedTo->ChronoWarpedByHouse)
			object->ReceiveDamage(&object->Health, 0, RulesClass::Instance->CrushWarhead, pLinkedTo, true, false, pSourceHouse);
		else
			object->ReceiveDamage(&object->Health, 0, RulesClass::Instance->CrushWarhead, pLinkedTo, true, false, pLinkedTo->Owner);
	}

	return fallOnSomething ? SkipGameCode2 : SkipGameCode;
}

DEFINE_HOOK(0x4DAD06, FootClass_AI_IsCrashing_VoiceAndSound, 0xA)
{
	enum { SkipVoiceAndSound = 0x4DADBC, ContinueAfter = 0x4DAD10 };

	GET(FootClass*, pThis, ESI);

	if (pThis->IsAttackedByLocomotor)
		return SkipVoiceAndSound;

	// Restore overriden instructions
	R->EAX(pThis->GetTechnoType());
	return ContinueAfter;
}

DEFINE_HOOK(0x4DB874, FootClass_SetLocation_Extra, 0xA)
{
	enum { SkipGameCode = 0x4DB88F };

	GET(FootClass*, pThis, ESI);
	const auto pParasite = pThis->ParasiteEatingMe;

	// Fix Ares's bug that parasite always on victim's location
	if (pParasite && pParasite->InLimbo)
		pParasite->SetLocation(pThis->Location);

	// Restore overriden instructions
	if (pThis->GetTechnoType()->OpenTopped)
		pThis->UpdatePassengerCoords();

	// Skip Ares's hook
	return SkipGameCode;
}

// Fix crash descent for aircraft/units off-map.
// In all three locomotors below, MapClass::In_Radar blocks position/coordinate updates
// when outside the map. This means crashing units off-map never descend to ground level
// (or reach their destination), so the cleanup code (fire death weapon, UnInit) never runs.
// The fix: at each locomotor's height/health check, treat off-map as ground-touch.
// FlyLocomotionClass::Process - height check after crash descent calculation.
// If off-map and crashing, skip the height > 0 check and go straight to ground-touch cleanup.
// The IsCrashing guard is needed because healthy non-moving airborne aircraft also reach this
// code path (Is_Moving()==false && Height>0) and must not be sent to cleanup.
DEFINE_HOOK(0x4CD797, FlyLocomotionClass_CrashDescent_OffMap, 0x5)
{
	enum { GroundTouchCleanup = 0x4CD7AA };

	GET(FlyLocomotionClass*, pThis, ESI);

	const auto pLinkedTo = pThis->LinkedTo;

	if (pLinkedTo->IsCrashing && !MapClass::Instance.IsWithinUsableArea(pLinkedTo->GetCoords()))
		return GroundTouchCleanup;

	return 0;
}

// JumpjetLocomotionClass::Process - height check before IsCrashing gate.
// If off-map, skip height check and go to the IsCrashing check directly.
DEFINE_HOOK(0x54CC16, JumpjetLocomotionClass_CrashDescent_OffMap, 0x8)
{
	enum { IsCrashingCheck = 0x54CC36 };

	GET(JumpjetLocomotionClass*, pThis, EDI);

	if (!MapClass::Instance.IsWithinUsableArea(pThis->LinkedTo->GetCoords()))
	{
		// Replicate the stack init from the stolen bytes (mov byte ptr [esp+11h], 0)
		// so the "fell on something" flag is properly zeroed for the crash path.
		REF_STACK(BYTE, fellOnSomething, STACK_OFFSET(0x34, -0x23));
		fellOnSomething = 0;
		return IsCrashingCheck;
	}

	return 0;
}

// RocketLocomotionClass::Process - health check after position update.
// If off-map, bypass the Health > 0 skip and force detonation/cleanup.
// Disable it since it prevents the regular OOB missile cruise.
/*DEFINE_HOOK(0x662FD5, RocketLocomotionClass_Process_OffMap, 0x6)
{
	enum { ForceCleanup = 0x662FDF };

	GET(RocketLocomotionClass*, pThis, EDI);

	if (!MapClass::Instance.IsWithinUsableArea(pThis->LinkedTo->GetCoords()))
		return ForceCleanup;

	return 0;
}*/

DEFINE_HOOK(0x4DEC7F, FootClass_Crash_FallingDownFix, 0x7)
{
	GET(FootClass*, pThis, ESI);

	if (pThis->IsFallingDown && !pThis->IsABomb && pThis->Locomotor)
	{
		if (const auto pJumpjet = locomotion_cast<JumpjetLocomotionClass*>(pThis->Locomotor))
			pJumpjet->State = JumpjetLocomotionClass::State::Crashing;
	}

	return 0;
}

#pragma region ClearTargetOnOwnerChanged

DEFINE_HOOK(0x70D4A0, AbstractClass_ClearTargetToMe_ClearManagerTarget, 0x5)
{
	GET(AbstractClass*, pThis, ECX);

	if (!pThis)
		return 0;

	for (const auto pTemporal : TemporalClass::Array)
	{
		if (pTemporal->Target == pThis)
			pTemporal->LetGo();
	}

	// WW don't clear target if the techno has airstrike manager.
	// No idea why, but for now we respect it and don't handle the airstrike target.
	//for (const auto pAirstrike : AirstrikeClass::Array)
	//{
	//	if (pAirstrike->Target == pThis)
	//		pAirstrike->ClearTarget();
	//}

	for (const auto pSpawn : SpawnManagerClass::Array)
	{
		if (pSpawn->Target == pThis)
			pSpawn->ResetTarget();
	}

	if (const auto pTechno = abstract_cast<TechnoClass*, true>(pThis))
		pTechno->LastTarget = nullptr;

	if (const auto pFoot = abstract_cast<FootClass*, true>(pThis))
		pFoot->LastDestination = nullptr;

	return 0;
}

DEFINE_HOOK(0x70D4FD, AbstractClass_ClearTargetToMe_ClearLastTarget, 0x6)
{
	GET(TechnoClass*, pTechno, ESI);
	GET(const bool, shouldClear, ECX);
	GET(AbstractClass*, pThis, EBP);

	if (pTechno->LastTarget == pThis && shouldClear)
		pTechno->LastTarget = nullptr;

	return 0;
}

#pragma endregion

#pragma region AIAirTargetingFix

DEFINE_HOOK(0x6F9B7E, TechnoClass_SelectAutoTarget_AIAirTargetingFix1, 0x5)
{
	return RulesExt::Global()->AIAirTargetingFix ? 0x6F9C56 : 0;
}

DEFINE_HOOK(0x6F9D13, TechnoClass_SelectAutoTarget_AIAirTargetingFix2, 0x7)
{
	enum { Ok = 0x6F9D1C, NotOK = 0x6F9D93 };

	if (!RulesExt::Global()->AIAirTargetingFix)
		return 0;

	GET_STACK(const int, canTargetRtti, STACK_OFFSET(0x6C, -0x58));
	GET(TechnoClass*, pTarget, EDI);

	bool canTarget = false;

	if ((canTargetRtti & 4) != 0)
		canTarget = pTarget->LastLayer != Layer::Underground;
	else
		canTarget = pTarget->LastLayer == Layer::Ground;

	return canTarget ? Ok : NotOK;
}

#pragma endregion

DEFINE_HOOK(0x4440B0, BuildingClass_KickOutUnit_CloningFacility, 0x6)
{
	enum { CheckFreeLinks = 0x4440BA, ContinueIn = 0x4440D7 };

	GET(BuildingTypeClass*, pFactoryType, EAX);

	if (!pFactoryType->WeaponsFactory || BuildingTypeExt::Fetch(pFactoryType)->CloningFacility)
		return CheckFreeLinks;

	return ContinueIn;
}

// Fixed the bug that building with Explodes=yes use Ares's rubble logic will cause it's owner cannot defeat normally
DEFINE_HOOK(0x441C76, BuildingClass_Destroy_Explode_RubbleFix, 0x5)
{
	enum { AfterSetC4Timer = 0x441C8F };

	GET(BuildingClass*, pThis, ESI);

	pThis->C4Timer.Start(pThis->Type->Explodes);
	return AfterSetC4Timer;
}

DEFINE_HOOK(0x65DE82, TeamTypeClass_CreateTeamMembers_Veterancy, 0x6)
{
	enum { SkipVeterancy = 0x65DEC0 };

	GET(TechnoTypeClass*, pTechnoType, EDI);

	return pTechnoType->Trainable ? 0 : SkipVeterancy;
}

#pragma region SellUnitFix

// Disallow sell action on wall overlays if mouse cursor is hovering on another object.
DEFINE_HOOK(0x692AD6, ScrollClass_ChooseAction_SellWall, 0x6)
{
	enum { NoSell = 0x692AFE };

	GET(ObjectClass*, pObject, ESI);

	return pObject ? NoSell : 0;
}

static bool inline CanBeSold(TechnoClass* pTechno, AbstractType rtti)
{
	if (rtti == AbstractType::Building)
		return true;

	if (rtti == AbstractType::Unit || rtti == AbstractType::Aircraft)
	{
		auto const pTypeExt = TechnoExt::Fetch(pTechno)->TypeExtData;

		if (pTypeExt->Unsellable.Get(RulesExt::Global()->UnitsUnsellable))
			return false;

		auto const pCell = MapClass::Instance.GetCellAt(pTechno->GetCenterCoords());

		if (auto const pBuilding = pCell->GetBuilding())
		{
			auto const pType = pBuilding->Type;

			if (BuildingTypeExt::Fetch(pType)->UnitSell.Get(pType->UnitRepair))
				return true;
		}
	}

	return false;
}

// Verify if object can be sold at event level.
DEFINE_HOOK(0x4C6F55, EventClass_Execute_Sell, 0x5)
{
	enum { SkipGameCode = 0x4C6FA8 };

	GET(TechnoClass*, pTechno, EDI);
	GET(const AbstractType, rtti, EAX);

	if (CanBeSold(pTechno, rtti))
		pTechno->Sell(-1);

	return SkipGameCode;
}

#pragma endregion

// Fixed the issue where non-repairer units needed sensors to attack cloaked friendly units.
DEFINE_JUMP(LJMP, 0x6FC278, 0x6FC289);

#pragma region LogicClasss_AI
namespace LogicUpdateTemp
{
	int UpdateIndex = -1;
}

DEFINE_HOOK(0x55B5FF, LogicClass_AI_UpdateObjects, 0x5)
{
	enum { SkipGameCode = 0x55B61B };

	GET(LogicClass*, pLogic, EDI);
	int& updateIdx = LogicUpdateTemp::UpdateIndex;
	const auto& items = pLogic->Items;

	for (updateIdx = 0; updateIdx < pLogic->Count; ++updateIdx)
	{
		const auto pObject = items[updateIdx];
		pObject->Update();
	}

	updateIdx = -1;
	return SkipGameCode;
}

// Fixed the bug that if object has been removed from LogicClass in Update(), next object will be skip.
DEFINE_HOOK(0x55BB09, LogicClass_RemoveObject_FixIndex, 0x6)
{
	int& updateIdx = LogicUpdateTemp::UpdateIndex;

	if (updateIdx == -1)
		return 0;

	GET(const int, findIdx, EAX);

	if (findIdx <= updateIdx)
		--updateIdx;

	return 0;
}

#pragma endregion

//Jul 7, 2025 - Fridge: Cursor Refresh rate fix(from 60 to game render rate)
DEFINE_HOOK(0x7B8536, StartMouseThread_AdjustMouseInterval, 0xA)
{

	// Original - Thread_Mouse_Args.Interval = 16ms
	Game::MouseThread.Interval = 1;

	return 0x7B8540;
}

// It should be <= instead of < here, because this will cause the unit to keep switching among multiple targets with the same amount of threat.
// Also <= is matched with the auto-targetting code.
DEFINE_HOOK(0x708A81, TechnoClass_CanRetaliate_CheckThreat, 0x5)
{
	enum { SkipRetaliate = 0x708B17, GoOtherChecks = 0x708AAA };

	GET(TechnoClass*, pThis, ESI);
	GET(ObjectClass*, pAttacker, EBP);

	return pThis->ThreatCoeffients(pAttacker, &CoordStruct::Empty) <= pThis->ThreatCoeffients((ObjectClass*)(pThis->Target), &CoordStruct::Empty) ? SkipRetaliate : GoOtherChecks;
}

DEFINE_HOOK_AGAIN(0x6F845D, TechnoClass_CanAutoTargetObject_Garrisonable, 0x6);
DEFINE_HOOK(0x6F833E, TechnoClass_CanAutoTargetObject_Garrisonable, 0x6)
{
	GET(TechnoClass*, pThis, EDI);
	GET(const bool, garrisonable, EAX);
	GET_STACK(const ThreatType, flags, STACK_OFFSET(0x3C, 0x4));

	const bool isFullMap = (flags & (ThreatType)3) == ThreatType::Normal; // Mission::Hunt and script is allowed
	R->AL(garrisonable && (isFullMap || pThis->MegaMissionIsAttackMove())); // Attack move is allowed because it can switch to Mission::Attack
	return 0;
}

// Fix the issue that the movement mission of jumpjet does not end correctly.
DEFINE_HOOK(0x4D4203, FootClass_MissionMove_EndCheckFix1, 0x6)
{
	GET(FootClass*, pThis, ESI);
	R->EAX(pThis->Destination && (!locomotion_cast<JumpjetLocomotionClass*>(pThis->Locomotor) || pThis->DistanceFrom(pThis->Destination) > Unsorted::LeptonsPerCell));
	return 0x4D4209;
}

// Replace IsMoving by IsMovingNow.
DEFINE_HOOK(0x4D4221, FootClass_MissionMove_EndCheckFix2, 0x6)
{
	GET(FootClass*, pThis, ESI);
	R->AL(pThis->Locomotor.GetInterfacePtr()->Is_Moving_Now());
	return 0x4D422D;
}

// Skip incorrect mission queued in InfantryClass::EnterIdleMode
DEFINE_JUMP(LJMP, 0x51CBE5, 0x51CC1F);

#pragma region SetHealthPercentageFix

DEFINE_HOOK(0x5F5C80, ObjectClass_SetHealthPercentage_Round, 0xA)
{
	enum { SkipGameCode = 0x5F5CBA };

	GET(ObjectClass* const, pThis, ECX);
	GET_STACK(const double, percentage, STACK_OFFSET(0x0, 0x4));

	pThis->Health = (percentage <= 0.0) ? 0 : Math::max(1, Game::F2I(pThis->GetType()->Strength * percentage + 0.5));

	return SkipGameCode;
}

DEFINE_HOOK(0x44A010, BuildingClass_Mission_Selling_SetUnitHealthPercentage, 0xA)
{
	enum { SkipGameCode = 0x44A03C };

	GET(UnitClass* const, pUnit, EBX);
	GET_STACK(const double, percentage, STACK_OFFSET(0xD0, -0xAC));

	pUnit->SetHealthPercentage(percentage);
	pUnit->EstimatedHealth = pUnit->Health;
	return SkipGameCode;
}

DEFINE_HOOK(0x73992B, UnitClass_TryToDeploy_SetBuildingHealthPercentage, 0x7)
{
	enum { SkipGameCode = 0x739956 };

	GET(const UnitClass* const, pThis, EBP);
	GET(BuildingClass* const, pBuilding, EBX);

	pBuilding->SetHealthPercentage(pThis->GetHealthPercentage());
	pBuilding->EstimatedHealth = pBuilding->Health;
	return SkipGameCode;
}

#pragma endregion

// According to the code comments of the open-sourced RA1, I believe that the check of IsMovingNow here is to prevent foots from starting a new mission at an unstoppable position in the cell.
// Then it is obvious that Jumpjet should not perform this check because Jumpjet's movement does not take the cell into account.
DEFINE_HOOK_AGAIN(0x521BA7, FootClass_ReadyToNextMission_MovingCheck, 0x6); // Infantry
DEFINE_HOOK(0x7442D6, FootClass_ReadyToNextMission_MovingCheck, 0x6) // Unit
{
	GET(FootClass*, pThis, ESI);
	bool result = false;

	if (RulesExt::Global()->ReadyToNextMission_MovingCheck || pThis->QueuedMission == Mission::Unload || pThis->CurrentMission == Mission::Enter
		|| pThis->CurrentMission == Mission::Capture || pThis->CurrentMission == Mission::Eaten || pThis->CurrentMission == Mission::Sabotage)
	{
		result = pThis->Locomotor.GetInterfacePtr()->Is_Moving_Now();
	}

	R->AL(result);
	return R->Origin() + 0xF;
}

// Although this may seem useless because locomotor also checks IsFallingDown. But just in case.
DEFINE_HOOK(0x7442AB, UnitClass_ReadyToNextMission_FallingDown, 0x6)
{
	enum { ReturnZero = 0x744383 };
	GET(FootClass*, pThis, ESI);
	return pThis->IsFallingDown ? ReturnZero : 0;
}

// sadly, useful for uncached voxels specifically, but no reason for the code to go to waste
DEFINE_HOOK(0x706F64, TechnoClass_RenderVoxelObject_SkipInvisibleSections, 0x0)
{
	enum { SkipLayer = 0x706FDF };

	GET(MotLib* const, pMotLib, EDI);

	// stolen code
	if (!pMotLib)
		return 0x706FBD;

	GET(int const, layer, EBX);
	GET_STACK(unsigned int const, frame, STACK_OFFSET(0x13C, 0x18));

	const auto mtx = pMotLib->GetLayerMatrix(layer, frame);

	if (mtx.row[0][0] == 0.0f && mtx.row[1][1] == 0.0f && mtx.row[2][2] == 0.0f)
		return SkipLayer;

	// stolen code
	R->EAX(frame);
	return 0x706F6F;
}

// https://modenc.renegadeprojects.com/IsLocomotor
// The natural landing position of the affected unit is controlled by its own pathfinding rules.
// This means that if the target is a unit that can originally move to the firer's cell, such as the original [ZEP],
// it will be attracted directly above the firer, then fall vertically to crush the firer while being destroyed itself.
namespace ImbueLocomotorTemp
{
	bool Imbuing = false;
}

static void __fastcall _ImbueLocomotor_SetDestination(FootClass* pThis, void*, AbstractClass* pDest, bool unk)
{
	ImbueLocomotorTemp::Imbuing = true;
	pThis->SetDestination(pDest, true);
	ImbueLocomotorTemp::Imbuing = false;
}
DEFINE_FUNCTION_JUMP(CALL6, 0x710326, _ImbueLocomotor_SetDestination)

DEFINE_HOOK(0x54B3E7, JumpjetLocomotionClass_Move_To_LocomotorWarheadFix, 0x5)
{
	return ImbueLocomotorTemp::Imbuing ? 0x54B3FC : 0;
}

DEFINE_HOOK(0x7120DD, TechnoTypeClass_GetRepairStepCost, 0x6)
{
	enum { SkipGameCode = 0x71210C };

	GET(TechnoTypeClass*, pType, ESI);
	GET(const int, cost, EAX);

	if (RulesExt::Global()->FixRepairStepCost)
		R->EAX(static_cast<int>((cost / std::max(static_cast<double>(pType->Strength) / RulesClass::Instance->RepairStep, 1.0)) * RulesClass::Instance->RepairPercent));
	else
		R->EAX(static_cast<int>((cost / std::max(pType->Strength / RulesClass::Instance->RepairStep, 1)) * RulesClass::Instance->RepairPercent));

	return SkipGameCode;
}

#pragma region ShroudFix

// These map cells are what SpySat skips revealing in MP normally.
static bool inline ShroudFix_IsCellInvalid(CellStruct* pMapCell)
{
	const int x = pMapCell->X;
	const int y = pMapCell->Y;
	auto const& rect = MapClass::Instance.MapRect;

	if (x == 7 && y == rect.Width + 5)
		return true;

	if (x == 13 && y == rect.Width + 11)
		return true;

	if (x == rect.Height + 13 && y == rect.Width + rect.Height - 15)
		return true;

	return false;
}

DEFINE_HOOK(0x6FB5E5, TechnoClass_DeleteGap_CellCheck, 0x5)
{
	enum { SkipCell = 0x6FB6F3 };

	GET(CellStruct*, pMapCell, EDX);

	if (ShroudFix_IsCellInvalid(pMapCell))
		return SkipCell;

	return 0;
}

DEFINE_HOOK(0x6FB2FB, TechnoClass_CreateGap_CellCheck, 0x5)
{
	enum { SkipCell = 0x6FB416 };

	GET(CellStruct*, pMapCell, EDX);

	if (ShroudFix_IsCellInvalid(pMapCell))
		return SkipCell;

	return 0;
}

// Replace the entire cell iterator loop for perf reasons.
DEFINE_HOOK(0x577AFF, MapClass_ResetShroud_CellCheck, 0x6)
{
	enum { SkipGameCode = 0x577B75 };

	auto& map = MapClass::Instance;
	map.CellIteratorReset();

	for (auto pCell = map.CellIteratorNext(); pCell; pCell = map.CellIteratorNext())
	{
		if (ShroudFix_IsCellInvalid(&pCell->MapCoords))
			continue;

		pCell->Flags &= ~(CellFlags::CenterRevealed | CellFlags::EdgeRevealed);
		pCell->AltFlags &= ~(AltCellFlags::Mapped | AltCellFlags::NoFog);
		pCell->ShroudCounter = 1;
		pCell->GapsCoveringThisCell = 0;
	}

	return SkipGameCode;
}

// Replace the entire cell iterator loop for perf reasons.
DEFINE_HOOK(0x577BF1, MapClass_ResetShroudForTMission_CellCheck, 0x6)
{
	enum { SkipGameCode = 0x577C57 };

	auto& map = MapClass::Instance;
	map.CellIteratorReset();

	for (auto pCell = map.CellIteratorNext(); pCell; pCell = map.CellIteratorNext())
	{
		if (ShroudFix_IsCellInvalid(&pCell->MapCoords))
			continue;

		pCell->Flags &= ~(CellFlags::CenterRevealed | CellFlags::EdgeRevealed);
		pCell->AltFlags &= ~(AltCellFlags::Mapped | AltCellFlags::NoFog);
	}

	return SkipGameCode;
}

#pragma endregion


#pragma region BalloonHoverPathingFix

DEFINE_HOOK(0x64D592, Game_PreProcessMegaMissionList_CheckForTargetCrdRecal1, 0x6)
{
	enum { SkipTargetCrdRecal = 0x64D598 };
	GET(TechnoClass*, pTechno, EBP);
	return pTechno->GetTechnoType()->BalloonHover ? SkipTargetCrdRecal : 0;
}

DEFINE_HOOK(0x64D575, Game_PreProcessMegaMissionList_CheckForTargetCrdRecal2, 0x6)
{
	enum { SkipTargetCrdRecal = 0x64D598 };
	GET(TechnoClass*, pTechno, EBP);
	return pTechno->GetTechnoType()->BalloonHover ? SkipTargetCrdRecal : 0;
}

DEFINE_HOOK(0x64D5C5, Game_PreProcessMegaMissionList_CheckForTargetCrdRecal3, 0x6)
{
	enum { SkipTargetCrdRecal = 0x64D659 };
	GET(TechnoClass*, pTechno, EBP);
	return pTechno->GetTechnoType()->BalloonHover ? SkipTargetCrdRecal : 0;
}

DEFINE_HOOK(0x51BFA2, InfantryClass_IsCellOccupied_Start, 0x6)
{
	enum { MoveOK = 0x51C02D };
	GET(InfantryClass*, pThis, EBP);
	return pThis->Type->BalloonHover && pThis->IsInAir() ? MoveOK : 0;
}

DEFINE_HOOK(0x73F0A7, UnitClass_IsCellOccupied_Start, 0x9)
{
	enum { MoveOK = 0x73F23F };
	GET(UnitClass*, pThis, ECX);
	return pThis->Type->BalloonHover && pThis->IsInAir() ? MoveOK : 0;
}

DEFINE_HOOK(0x4D62C0, FootClass_ApproachTarget_CheckArcCell, 0x6)
{
	GET(FootClass*, pThis, EBX);

	if (pThis->GetTechnoType()->BalloonHover && pThis->IsInAir())
	{
		R->AL(true);
		return 0x4D6425;
	}

	return 0;
}

#pragma endregion

#pragma region TabOnTechnoDestroyedFix

// Skip the vanilla call at HouseClass::RegisterUnpresent.
// This should be called when the techno is destroyed, not disappeared.
DEFINE_JUMP(LJMP, 0x502630, 0x50263B);

DEFINE_HOOK(0x7015A2, TechnoClass_SetOwningHouse_RefreshSidebar, 0x6)
{
	GET(TechnoClass*, pThis, ESI);
	SidebarClass::Instance.OnTechnoDestroyed(pThis);
	return 0;
}

DEFINE_HOOK(0x5F6609, ObjectClass_UnInit_RefreshSidebar, 0x9)
{
	GET(TechnoClass*, pThis, ESI);
	pThis->KillPassengers(nullptr);
	SidebarClass::Instance.OnTechnoDestroyed(pThis);
	return 0x5F6612;
}

#pragma endregion

// Fixed the issue that the time for units in the area guard mission to reacquire targets after eliminating the target is significantly longer than that in other missions
DEFINE_HOOK(0x707A2E, TechnoClass_PointerExpired_TargetExpired, 0x5)
{
	GET(TechnoClass*, pThis, ESI);

	if (pThis->GetCurrentMission() == Mission::Area_Guard)
	{
		if (pThis->UpdateTimer.GetTimeLeft() > 10 && !Unsorted::ScenarioInit)
			pThis->UpdateTimer.Start(pThis->TargetingTimer.GetTimeLeft());
	}
	return 0;
}

DEFINE_HOOK_AGAIN(0x73583C, Remove_UnInitFix, 0x6) // UnitClass::DTOR
DEFINE_HOOK(0x71A9CD, Remove_UnInitFix, 0x6) // TemporalClass::Update
{
	GET(FootClass*, pPassenger, EAX);

	pPassenger->UnInit();
	return R->Origin() + 0x9;
}

#pragma region VoxelLightingFix

// Fixes VoxelAnimClass::DrawIt and BulletClass::DrawAVXL VXL rendering
// lacking proper double-light source (ambient + directional + specular)
// that TechnoClass uses via sub_753D00, making them appear darker.

DEFINE_HOOK(0x749D97, VoxelAnimClass_DrawIt_LightingFix, 0x5)
{
	GET(VoxLib*, pVXL, EBP);
	GET(Matrix3D*, pMatrix, EAX);
	Drawing::SetupVoxelDoubleLighting(pVXL, 0, 0, pMatrix, &Drawing::VoxelTransformMatrix, &Game::VoxelLightSource, 3.0);
	return 0x749DA8;
}

DEFINE_HOOK(0x46B0E1, BulletClass_DrawAVXL_LightingFix, 0x5)
{
	GET(VoxLib*, pVXL, ESI);
	GET(Matrix3D*, pMatrix, EAX);

	Drawing::SetupVoxelDoubleLighting(pVXL, 0, 0, pMatrix, &Drawing::VoxelTransformMatrix, &Game::VoxelLightSource, 3.0);
	R->Stack(STACK_OFFSET(0xF4, -0xDC), pVXL);
	return 0x46B0F6;
}

#pragma endregion

DEFINE_HOOK_AGAIN(0x701681, TechnoClass_SetOwningHouse_TunnelFix, 0x6)
DEFINE_HOOK(0x701664, TechnoClass_SetOwningHouse_TunnelFix, 0x6)
{
	GET(TechnoClass*, pThis, ESI);
	R->AL(pThis->InLimbo || (abstract_cast<FootClass*>(pThis) && static_cast<FootClass*>(pThis)->TubeIndex != -1));
	return R->Origin() + 0x6;
}

// Vanilla check logic is wrong, so we re-implement it
DEFINE_HOOK(0x554AAD, LightSourceClass_ChangeLevels_CheckBefore, 0x6)
{
	enum { ContinueIn = 0x554AC0, ReturnFromFunction = 0x554AE1 };

	GET(LightSourceClass*, pThis, ECX);
	GET(const int, intensity, ESI);
	REF_STACK(const TintStruct, tint, STACK_OFFSET(0x8, 0x8));

	if (pThis->LightIntensity == intensity && pThis->LightTint == tint)
		return ReturnFromFunction;

	R->EDI(tint.Blue);
	return ContinueIn;
}

DEFINE_HOOK(0x4DA90E, FootClass_AI_WalkRateZeroProtect, 0x6)
{
	GET(TechnoTypeClass*, pType, ECX);

	if (pType->WalkRate != 0)
		return 0;

	R->EDX(1);
	return 0x4DA914;
}

DEFINE_HOOK(0x454BF1, BuildingClass_UpdatePoweredAnim_Temporal, 0x6)
{
	enum { ReturnFromFunction = 0x454CD3 };

	GET(BuildingClass*, pThis, ESI);

	return pThis->TemporalTargetingMe && !RulesExt::Global()->Temporal_KillPoweredAnim ? ReturnFromFunction : 0;
}

DEFINE_HOOK(0x70F853, TechnoClass_Guard_OnLocomotorMoving, 0x6)
{
	GET(TechnoClass* const, pThis, ESI);

	auto const pFoot = abstract_cast<FootClass*, true>(pThis);
	return pFoot && pFoot->IsAttackedByLocomotor ? 0x70F85F : 0;
}

DEFINE_HOOK(0x6EA661, TeamClass_CanAddMember_CrashOrSinking, 0x6)
{
	enum { ReturnFalse = 0x6EA856 };

	GET(FootClass*, pMember, ESI);

	return (pMember->IsCrashing && !pMember->IsAttackedByLocomotor) || pMember->IsSinking ? ReturnFalse : 0;
}

DEFINE_HOOK(0x6F1E54, TeamTypeClass_CanRecruitUnit_CrashOrSinking, 0x6)
{
	enum { ReturnFalse = 0x6F1F1A };

	GET(FootClass*, pUnit, ESI);

	return (pUnit->IsCrashing && !pUnit->IsAttackedByLocomotor) || pUnit->IsSinking ? ReturnFalse : 0;
}

DEFINE_HOOK(0x6F1FEF, TeamTypeClass_ProcessTaskForce_MovementZone, 0x7)
{
	GET(TeamTypeClass*, pTeamType, ESI);
	GET(TechnoTypeClass*, pTechnoType, EAX);
	const auto pTechnoTypeExt = TechnoTypeExt::Fetch(pTechnoType);
	auto AddMovement = reinterpret_cast<MovementZone(__fastcall*)(MovementZone, MovementZone)>(0x5889F0);

	for (const auto pPayloadType : pTechnoTypeExt->InitialPayload_Types)
		pTeamType->TaskForceMovementZone = AddMovement(pPayloadType->MovementZone, pTeamType->TaskForceMovementZone);

	return 0;
}

DEFINE_HOOK(0x41FF2C, AITriggerTypeClass_ConditionMet_NavalTransports, 0x6)
{
	GET(TeamTypeClass*, pTeamType, EDI);
	GET(const MovementZone, movementZone, ESI);

	// Amphibious and flying pathfinding use the combined zone's connectivity.
	// Requiring different zones first would incorrectly reject connected bases.
	const bool needsTransportRoute = movementZone != MovementZone::Amphibious
		&& movementZone != MovementZone::AmphibiousCrusher
		&& movementZone != MovementZone::AmphibiousDestroyer
		&& movementZone != MovementZone::Fly;
	R->AL(pTeamType->field_F1 && needsTransportRoute);
	return 0x41FF32;
}

DEFINE_HOOK(0x41FF00, AITriggerTypeClass_ConditionMet_ScriptReachability, 0x8)
{
	enum { ReturnTrue = 0x41FFC0 };

	GET(TeamTypeClass*, pTeamType, EDI);

	return ScriptExt::RequiresTargetReachability(pTeamType->ScriptType) ? 0 : ReturnTrue;
}

DEFINE_HOOK(0x706085, TechnoClass_DrawShape_Disguise_Palette, 0x7)
{
	enum { ApplyLightConvert = 0x706106, Others = 0x7060A9 };

	GET(ObjectTypeClass*, pDisguise, EAX);
	const auto whatAmDisguise = pDisguise->WhatAmI();

	if (whatAmDisguise == AbstractType::OverlayType || whatAmDisguise == AbstractType::TerrainType)
	{
		GET(TechnoClass*, pThis, ESI);
		const auto pCell = pThis->GetCell();
		ConvertClass* pConvert = nullptr;
		WORD intensity = 0;

		const auto pPalettes = whatAmDisguise == TerrainTypeClass::AbsID
			? TerrainTypeExt::Fetch(static_cast<TerrainTypeClass*>(pDisguise))->Palette
			: OverlayTypeExt::Fetch(static_cast<OverlayTypeClass*>(pDisguise))->Palette;

		if (pPalettes)
		{
			const int wallOwnerIndex = pCell->WallOwnerIndex;
			int colorSchemeIndex = -1;

			if (wallOwnerIndex != -1)
				colorSchemeIndex = HouseClass::Array[wallOwnerIndex]->ColorSchemeIndex;
			else
				colorSchemeIndex = HouseClass::CurrentPlayer->ColorSchemeIndex;

			pConvert = pPalettes->Items[colorSchemeIndex]->LightConvert;
			intensity = pCell->Intensity_Normal;
		}
		else if (pCell->LightConvert)
		{
			pConvert = pCell->LightConvert;
			intensity = pCell->Intensity_Terrain;
		}
		else
		{
			pCell->InitLightConvert();
			pConvert = pCell->LightConvert;
			intensity = pCell->Intensity_Terrain;
		}

		R->EBX(pConvert);
		R->ECX(intensity);
		return ApplyLightConvert;
	}

	return Others;
}

DEFINE_HOOK(0x6FA4C6, TechnoClass_AI_ResetTarget_Spawns, 0x5)
{
	GET(TechnoClass*, pThis, ESI);

	if (const auto pManager = pThis->SpawnManager)
		pManager->ResetTarget();

	return 0;
}

static void AdjustThreatRegionsSafe(int* regions, int regionCount, int region, int absThreat, bool neg)
{
	static constexpr int offsets[9] = { -131, -130, -129, -1, 0, 1, 129, 130, 131 };
	static constexpr int shifts[9] = { 2, 1, 2, 1, 0, 1, 2, 1, 2 };

	if (!regions || regionCount <= 0)
		return;

	for (int i = 0; i < 9; ++i)
	{
		const std::int64_t index = static_cast<std::int64_t>(region) + offsets[i];

		if (index < 0 || index >= regionCount)
			continue;

		const int delta = absThreat >> shifts[i];
		int value = regions[index] + (neg ? -delta : delta);

		if (value < 0)
			value = 0;

		regions[index] = value;
	}
}

DEFINE_HOOK(0x4FA307, HouseClass_AdjustThreats_ThreatBoundsFix, 0x6)
{
	GET(HouseClass*, pThis, EBP);

	if (!pThis)
		return 0;

	GET(const int, region, EBX);
	GET(const int, absThreat, ESI);
	GET(const int, neg, EDI);

	AdjustThreatRegionsSafe(reinterpret_cast<int*>(pThis->ThreatPosedEstimates), 130 * 130, region, absThreat, neg != 0);
	return 0x4FA343;
}
