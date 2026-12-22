#include "Body.h"

#include <Ext/Bullet/Trajectories/PhobosActualTrajectory.h>

BulletTypeExt::ExtContainer BulletTypeExt::ExtMap;

double BulletTypeExt::GetAdjustedGravity(BulletTypeClass* pType)
{
	auto const pData = BulletTypeExt::Fetch(pType);
	auto const nGravity = pData->Gravity.Get(RulesClass::Instance->Gravity);
	return pType->Floater ? nGravity * 0.5 : nGravity;
}

BulletTypeClass* BulletTypeExt::GetDefaultBulletType()
{
	BulletTypeClass* pType = BulletTypeClass::Find(NONE_STR);

	if (pType)
		return pType;

	return GameCreate<BulletTypeClass>(NONE_STR);
}

// =============================
// load / save

void BulletTypeExt::LoadFromINIFile(CCINIClass* const pINI)
{
	auto pThis = this->OwnerObject();
	const char* pSection = pThis->ID;
	INI_EX exINI(pINI);

	this->Armor.Read(exINI, pSection, "Armor");
	this->Interceptable.Read(exINI, pSection, "Interceptable");
	this->Interceptable_DeleteOnIntercept.Read(exINI, pSection, "Interceptable.DeleteOnIntercept");
	this->Interceptable_WeaponOverride.Read<true>(exINI, pSection, "Interceptable.WeaponOverride");
	this->Gravity.Read(exINI, pSection, "Gravity");
	this->Vertical_AircraftFix.Read(exINI, pSection, "Vertical.AircraftFix");
	this->VerticalInitialFacing.Read(exINI, pSection, "VerticalInitialFacing");

	this->TrajectoryType.LoadFromINI(pINI, pSection);

	this->LifeDuration.Read(exINI, pSection, "LifeDuration");
	this->NoTargetLifeTime.Read(exINI, pSection, "NoTargetLifeTime");
	this->CreateCapacity.Read(exINI, pSection, "CreateCapacity");
	this->RetargetInterval.Read(exINI, pSection, "RetargetInterval");
	this->RetargetInterval = Math::max(1, this->RetargetInterval);
	this->RetargetRadius.Read(exINI, pSection, "RetargetRadius");
	this->RetargetHouses.Read(exINI, pSection, "RetargetHouses");
	this->Synchronize.Read(exINI, pSection, "Synchronize");
	this->PeacefulVanish.Read(exINI, pSection, "PeacefulVanish");
	this->ApplyRangeModifiers.Read(exINI, pSection, "ApplyRangeModifiers");
	this->UseDisperseCoord.Read(exINI, pSection, "UseDisperseCoord");

	this->PassDetonate.Read(exINI, pSection, "PassDetonate");
	this->PassDetonateLocal.Read(exINI, pSection, "PassDetonateLocal");
	this->PassDetonateWarhead.Read<true>(exINI, pSection, "PassDetonateWarhead");
	this->PassDetonateDamage.Read(exINI, pSection, "PassDetonateDamage");
	this->PassDetonateDelay.Read(exINI, pSection, "PassDetonateDelay");
	this->PassDetonateDelay = Math::max(1, this->PassDetonateDelay);
	this->PassDetonateInitialDelay.Read(exINI, pSection, "PassDetonateInitialDelay");
	this->PassDetonateInitialDelay = Math::max(0, this->PassDetonateInitialDelay);
	this->ProximityImpact.Read(exINI, pSection, "ProximityImpact");
	this->ProximityWarhead.Read<true>(exINI, pSection, "ProximityWarhead");
	this->ProximityDamage.Read(exINI, pSection, "ProximityDamage");
	this->ProximityRadius.Read(exINI, pSection, "ProximityRadius");
	this->ProximityDirect.Read(exINI, pSection, "ProximityDirect");
	this->ProximityMedial.Read(exINI, pSection, "ProximityMedial");
	this->ProximityAllies.Read(exINI, pSection, "ProximityAllies");
	this->ProximityFlight.Read(exINI, pSection, "ProximityFlight");
	this->ProximitySphere.Read(exINI, pSection, "ProximitySphere");
	this->ThroughVehicles.Read(exINI, pSection, "PassThroughVehicles");
	this->ThroughBuilding.Read(exINI, pSection, "PassThroughBuilding");
	this->DamageEdgeAttenuation.Read(exINI, pSection, "DamageEdgeAttenuation");
	this->DamageEdgeAttenuation = Math::max(0.0, this->DamageEdgeAttenuation);
	this->DamageCountAttenuation.Read(exINI, pSection, "DamageCountAttenuation");
	this->DamageCountAttenuation = Math::max(0.0, this->DamageCountAttenuation);

	this->DisperseWeapons.Read(exINI, pSection, "DisperseWeapons");
	this->DisperseBursts.Read(exINI, pSection, "DisperseBursts");
	this->DisperseCounts.Read(exINI, pSection, "DisperseCounts");
	this->DisperseDelays.Read(exINI, pSection, "DisperseDelays");
	this->DisperseCycle.Read(exINI, pSection, "DisperseCycle");
	this->DisperseInitialDelay.Read(exINI, pSection, "DisperseInitialDelay");
	this->DisperseEffectiveRange.Read(exINI, pSection, "DisperseEffectiveRange");
	this->DisperseSeparate.Read(exINI, pSection, "DisperseSeparate");
	this->DisperseRetarget.Read(exINI, pSection, "DisperseRetarget");
	this->DisperseLocation.Read(exINI, pSection, "DisperseLocation");
	this->DisperseTendency.Read(exINI, pSection, "DisperseTendency");
	this->DisperseHolistic.Read(exINI, pSection, "DisperseHolistic");
	this->DisperseMarginal.Read(exINI, pSection, "DisperseMarginal");
	this->DisperseDoRepeat.Read(exINI, pSection, "DisperseDoRepeat");
	this->DisperseSuicide.Read(exINI, pSection, "DisperseSuicide");
	this->DisperseFromFirer.Read(exINI, pSection, "DisperseFromFirer");
	this->DisperseFaceCheck.Read(exINI, pSection, "DisperseFaceCheck");
	this->DisperseForceFire.Read(exINI, pSection, "DisperseForceFire");
	this->DisperseCoord.Read(exINI, pSection, "DisperseCoord");

	this->Shrapnel_AffectsGround.Read(exINI, pSection, "Shrapnel.AffectsGround");
	this->Shrapnel_AffectsBuildings.Read(exINI, pSection, "Shrapnel.AffectsBuildings");
	this->Shrapnel_UseWeaponTargeting.Read(exINI, pSection, "Shrapnel.UseWeaponTargeting");
	this->Shrapnel_IgnoreHitBuildings.Read(exINI, pSection, "Shrapnel.IgnoreHitBuildings");
	this->Shrapnel_ObeyWarheadTriggerConditions.Read(exINI, pSection, "Shrapnel.ObeyWarheadTriggerConditions");
	this->ClusterScatter_Min.Read(exINI, pSection, "ClusterScatter.Min");
	this->ClusterScatter_Max.Read(exINI, pSection, "ClusterScatter.Max");
	this->SubjectToLand.Read(exINI, pSection, "SubjectToLand");
	this->SubjectToLand_Detonate.Read(exINI, pSection, "SubjectToLand.Detonate");
	this->SubjectToWater.Read(exINI, pSection, "SubjectToWater");
	this->SubjectToWater_Detonate.Read(exINI, pSection, "SubjectToWater.Detonate");
	this->AAOnly.Read(exINI, pSection, "AAOnly");
	this->Arcing_AllowElevationInaccuracy.Read(exINI, pSection, "Arcing.AllowElevationInaccuracy");
	this->Arcing_ConsiderBuildingFoundation.Read(exINI, pSection, "Arcing.ConsiderBuildingFoundation");
	this->ReturnWeapon.Read<true>(exINI, pSection, "ReturnWeapon");
	this->ReturnWeapon_ApplyFirepowerMult.Read(exINI, pSection, "ReturnWeapon.ApplyFirepowerMult");
	this->SubjectToSolid.Read(exINI, pSection, "SubjectToBuildings");
	this->SubjectToGround.Read(exINI, pSection, "SubjectToGround");

	this->BallisticScatter_IncreaseByRange.Read(exINI, pSection, "BallisticScatter.IncreaseByRange");
	this->BallisticScatter_MinRange.Read(exINI, pSection, "BallisticScatter.MinRange");
	this->BallisticScatter_MaxRange.Read(exINI, pSection, "BallisticScatter.MaxRange");
	this->BallisticScatter_Min_InMinRange.Read(exINI, pSection, "BallisticScatter.Min.InMinRange");
	this->BallisticScatter_Min_InMaxRange.Read(exINI, pSection, "BallisticScatter.Min.InMaxRange");
	this->BallisticScatter_Max_InMinRange.Read(exINI, pSection, "BallisticScatter.Max.InMinRange");
	this->BallisticScatter_Max_InMaxRange.Read(exINI, pSection, "BallisticScatter.Max.InMaxRange");
	this->BallisticScatter_Chance.Read(exINI, pSection, "BallisticScatter.Chance");

	this->Splits.Read(exINI, pSection, "Splits");
	this->AirburstSpread.Read(exINI, pSection, "AirburstSpread");
	this->RetargetAccuracy.Read(exINI, pSection, "RetargetAccuracy");
	this->RetargetSelf.Read(exINI, pSection, "RetargetSelf");
	this->RetargetSelf_Probability.Read(exINI, pSection, "RetargetSelf.Probability");
	this->AroundTarget.Read(exINI, pSection, "AroundTarget");
	this->Airburst_UseCluster.Read(exINI, pSection, "Airburst.UseCluster");
	this->Airburst_RandomClusters.Read(exINI, pSection, "Airburst.RandomClusters");
	this->Airburst_TargetAsSource.Read(exINI, pSection, "Airburst.TargetAsSource");
	this->Airburst_TargetAsSource_SkipHeight.Read(exINI, pSection, "Airburst.TargetAsSource.SkipHeight");
	this->Splits_TargetingDistance.Read(exINI, pSection, "Splits.TargetingDistance");
	this->Splits_TargetingDistance_Cylindrical.Read(exINI, pSection, "Splits.TargetingDistance.Cylindrical");
	this->Splits_AllowRepeatTargets.Read(exINI, pSection, "Splits.AllowRepeatTargets");
	this->Splits_TargetCellRange.Read(exINI, pSection, "Splits.TargetCellRange");
	this->Splits_UseWeaponTargeting.Read(exINI, pSection, "Splits.UseWeaponTargeting");
	this->AirburstWeapon_ApplyFirepowerMult.Read(exINI, pSection, "AirburstWeapon.ApplyFirepowerMult");
	this->AirburstWeapon_SourceScatterMin.Read(exINI, pSection, "AirburstWeapon.SourceScatterMin");
	this->AirburstWeapon_SourceScatterMax.Read(exINI, pSection, "AirburstWeapon.SourceScatterMax");
	this->AirburstWeapon_UseFiringEffects.Read(exINI, pSection, "AirburstWeapon.UseFiringEffects");
	this->AirburstWeapon_HeadToTarget.Read(exINI, pSection, "AirburstWeapon.HeadToTarget");
	this->AirburstWeapon_RadialFireSegments.Read(exINI, pSection, "AirburstWeapon.RadialFireSegments");
	this->Parachuted.Read(exINI, pSection, "Parachuted");
	this->Parachuted_FallRate.Read(exINI, pSection, "Parachuted.FallRate");
	this->Parachuted_MaxFallRate.Read(exINI, pSection, "Parachuted.MaxFallRate");
	this->BombParachute.Read(exINI, pSection, "BombParachute");
	this->AU.Read(exINI, pSection, "AU");
	this->MissileKeepTargetCoord.Read(exINI, pSection, "MissileKeepTargetCoord");
	this->MissileSafetyAltitude.Read(exINI, pSection, "MissileSafetyAltitude");

	// Ares 0.7
	this->BallisticScatter_Min.Read(exINI, pSection, "BallisticScatter.Min");
	this->BallisticScatter_Max.Read(exINI, pSection, "BallisticScatter.Max");

	INI_EX exArtINI(CCINIClass::INI_Art);

	if (strlen(pThis->ImageFile))
		pSection = pThis->ImageFile;

	this->LaserTrail_Types.Read(exArtINI, pSection, "LaserTrail.Types");

	this->ZAdjust.Read(exArtINI, pSection, "ZAdjust");

	this->TrajectoryValidation();
	this->HasFallingTrajectory = this->Parachuted || pThis->Vertical || (pThis->ROT == 0 && !pThis->Arcing && !pThis->Inviso);
}

void BulletTypeExt::TrajectoryValidation() const
{
	auto pThis = this->OwnerObject();
	const char* pSection = pThis->ID;

	// Trajectory validation combined with other projectile behaviour.
	if (const auto pTrajType = this->TrajectoryType.get())
	{
		if (pThis->Arcing)
		{
			Debug::Log("[Developer warning] [%s] has Trajectory set together with Arcing. Arcing has been set to false.\n", pSection);
			pThis->Arcing = false;
		}

		if (pThis->Inviso)
		{
			Debug::Log("[Developer warning] [%s] has Trajectory set together with Inviso. Inviso has been set to false.\n", pSection);
			pThis->Inviso = false;
		}

		if (pThis->ROT)
		{
			Debug::Log("[Developer warning] [%s] has Trajectory set together with ROT value other than 0. ROT has been set to 0.\n", pSection);
			pThis->ROT = 0;
		}

		if (pThis->Vertical)
		{
			Debug::Log("[Developer warning] [%s] has Trajectory set together with Vertical. Vertical has been set to false.\n", pSection);
			pThis->Vertical = false;
		}

		if (pThis->Arm) // 0x4E11F0
			pThis->Arm = 0;

		if (pThis->Ranged) // 0x467C1C
		{
			pThis->Ranged = false;
			// To avoid inappropriate behavior, this will only apply to ProjectileRange
			pTrajType->Ranged = true;
		}

		const auto flag = pTrajType->Flag();

		if (flag == TrajectoryFlag::Straight || flag == TrajectoryFlag::Bombard)
		{
			if (this->SubjectToGround)
				static_cast<ActualTrajectoryType*>(pTrajType)->SubjectToGround = true;
		}
	}
}

template <typename T>
void BulletTypeExt::Serialize(T& Stm)
{
	Stm
		.Process(this->Armor)
		.Process(this->Interceptable)
		.Process(this->Interceptable_DeleteOnIntercept)
		.Process(this->Interceptable_WeaponOverride)
		.Process(this->LaserTrail_Types)
		.Process(this->Gravity)
		.Process(this->Vertical_AircraftFix)
		.Process(this->VerticalInitialFacing)

		.Process(this->TrajectoryType)

		.Process(this->LifeDuration)
		.Process(this->NoTargetLifeTime)
		.Process(this->CreateCapacity)
		.Process(this->RetargetInterval)
		.Process(this->RetargetRadius)
		.Process(this->RetargetHouses)
		.Process(this->Synchronize)
		.Process(this->PeacefulVanish)
		.Process(this->ApplyRangeModifiers)
		.Process(this->UseDisperseCoord)

		.Process(this->PassDetonate)
		.Process(this->PassDetonateLocal)
		.Process(this->PassDetonateWarhead)
		.Process(this->PassDetonateDamage)
		.Process(this->PassDetonateDelay)
		.Process(this->PassDetonateInitialDelay)
		.Process(this->ProximityImpact)
		.Process(this->ProximityWarhead)
		.Process(this->ProximityDamage)
		.Process(this->ProximityRadius)
		.Process(this->ProximityDirect)
		.Process(this->ProximityMedial)
		.Process(this->ProximityAllies)
		.Process(this->ProximityFlight)
		.Process(this->ProximitySphere)
		.Process(this->ThroughVehicles)
		.Process(this->ThroughBuilding)
		.Process(this->DamageEdgeAttenuation)
		.Process(this->DamageCountAttenuation)

		.Process(this->DisperseWeapons)
		.Process(this->DisperseBursts)
		.Process(this->DisperseCounts)
		.Process(this->DisperseDelays)
		.Process(this->DisperseCycle)
		.Process(this->DisperseInitialDelay)
		.Process(this->DisperseEffectiveRange)
		.Process(this->DisperseSeparate)
		.Process(this->DisperseRetarget)
		.Process(this->DisperseLocation)
		.Process(this->DisperseTendency)
		.Process(this->DisperseHolistic)
		.Process(this->DisperseMarginal)
		.Process(this->DisperseDoRepeat)
		.Process(this->DisperseSuicide)
		.Process(this->DisperseFromFirer)
		.Process(this->DisperseFaceCheck)
		.Process(this->DisperseForceFire)
		.Process(this->DisperseCoord)

		.Process(this->Shrapnel_AffectsGround)
		.Process(this->Shrapnel_AffectsBuildings)
		.Process(this->Shrapnel_UseWeaponTargeting)
		.Process(this->Shrapnel_IgnoreHitBuildings)
		.Process(this->Shrapnel_ObeyWarheadTriggerConditions)
		.Process(this->ClusterScatter_Min)
		.Process(this->ClusterScatter_Max)
		.Process(this->BallisticScatter_Min)
		.Process(this->BallisticScatter_Max)
		.Process(this->SubjectToLand)
		.Process(this->SubjectToLand_Detonate)
		.Process(this->SubjectToWater)
		.Process(this->SubjectToWater_Detonate)
		.Process(this->AAOnly)
		.Process(this->Arcing_AllowElevationInaccuracy)
		.Process(this->Arcing_ConsiderBuildingFoundation)
		.Process(this->ReturnWeapon)
		.Process(this->ReturnWeapon_ApplyFirepowerMult)
		.Process(this->SubjectToSolid)
		.Process(this->SubjectToGround)
		.Process(this->BallisticScatter_IncreaseByRange)
		.Process(this->BallisticScatter_MinRange)
		.Process(this->BallisticScatter_MaxRange)
		.Process(this->BallisticScatter_Min_InMinRange)
		.Process(this->BallisticScatter_Min_InMaxRange)
		.Process(this->BallisticScatter_Max_InMinRange)
		.Process(this->BallisticScatter_Max_InMaxRange)
		.Process(this->BallisticScatter_Chance)
		.Process(this->Splits)
		.Process(this->AirburstSpread)
		.Process(this->RetargetAccuracy)
		.Process(this->RetargetSelf)
		.Process(this->RetargetSelf_Probability)
		.Process(this->AroundTarget)
		.Process(this->Airburst_UseCluster)
		.Process(this->Airburst_RandomClusters)
		.Process(this->Airburst_TargetAsSource)
		.Process(this->Airburst_TargetAsSource_SkipHeight)
		.Process(this->Splits_TargetingDistance)
		.Process(this->Splits_TargetingDistance_Cylindrical)
		.Process(this->Splits_AllowRepeatTargets)
		.Process(this->Splits_TargetCellRange)
		.Process(this->Splits_UseWeaponTargeting)
		.Process(this->AirburstWeapon_ApplyFirepowerMult)
		.Process(this->AirburstWeapon_SourceScatterMin)
		.Process(this->AirburstWeapon_SourceScatterMax)
		.Process(this->AirburstWeapon_UseFiringEffects)
		.Process(this->AirburstWeapon_HeadToTarget)
		.Process(this->AirburstWeapon_RadialFireSegments)
		.Process(this->Parachuted)
		.Process(this->Parachuted_FallRate)
		.Process(this->Parachuted_MaxFallRate)
		.Process(this->BombParachute)
		.Process(this->AU)
		.Process(this->ZAdjust)
		.Process(this->MissileKeepTargetCoord)
		.Process(this->MissileSafetyAltitude)
		.Process(this->HasFallingTrajectory)

		.Process(this->TrajectoryType) // just keep this shit at last
		;
}

void BulletTypeExt::LoadFromStream(PhobosStreamReader& Stm)
{
	ObjectTypeExt::LoadFromStream(Stm);
	this->Serialize(Stm);
}

void BulletTypeExt::SaveToStream(PhobosStreamWriter& Stm)
{
	ObjectTypeExt::SaveToStream(Stm);
	this->Serialize(Stm);
}


// =============================
// container

BulletTypeExt::ExtContainer::ExtContainer() : Container("BulletTypeClass") {}

BulletTypeExt::ExtContainer::~ExtContainer() = default;

// =============================
// container hooks

DEFINE_HOOK(0x46BDD9, BulletTypeClass_CTOR, 0x5)
{
	GET(BulletTypeClass*, pItem, EAX);

	BulletTypeExt::ExtMap.TryAllocate(pItem);

	return 0;
}

DEFINE_HOOK(0x46C8B6, BulletTypeClass_SDDTOR, 0x6)
{
	GET(BulletTypeClass*, pItem, ESI);
	BulletTypeExt::ExtMap.Remove(pItem);
	return 0;
}

//DEFINE_HOOK_AGAIN(0x46C429, BulletTypeClass_LoadFromINI, 0xA)// Section dont exist!
DEFINE_HOOK(0x46C41C, BulletTypeClass_LoadFromINI, 0xA)
{
	GET(BulletTypeClass*, pItem, ESI);
	GET_STACK(CCINIClass*, pINI, 0x90);

	BulletTypeExt::ExtMap.LoadFromINI(pItem, pINI);
	return 0;
}
