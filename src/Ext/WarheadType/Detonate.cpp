#include "Body.h"

#include <Ext/Anim/Body.h>
#include <Ext/SWType/Body.h>
#include <Ext/Techno/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Ext/TEvent/Body.h>
#include <InfantryClass.h>
#include <Misc/FlyingStrings.h>
#include <Utilities/Helpers.Alex.h>
#include <Utilities/AresFunctions.h>
#include <Ext/CaptureManager/Body.h>

#pragma region CreateGap Calls

static void __stdcall Sub_4ADEE0(char a1, DWORD a2)
{
	JMP_STD(0x4ADEE0);
}

static void __stdcall Sub_4ADCD0(char a1, DWORD a2)
{
	JMP_STD(0x4ADCD0);
}

#pragma endregion

struct InvokerGuard
{
	WarheadTypeExt* pExt;
	TechnoClass* pOldInvoker;

	InvokerGuard(WarheadTypeExt* pExt, TechnoClass* pInvoker)
		: pExt(pExt), pOldInvoker(pExt->DamageAreaInvoker)
	{
		pExt->DamageAreaInvoker = pInvoker;
	}

	~InvokerGuard()
	{
		pExt->DamageAreaInvoker = pOldInvoker;
	}
};

void WarheadTypeExt::Detonate(TechnoClass* pOwner, HouseClass* pHouse, BulletExt* pBulletExt, CoordStruct coords)
{
	InvokerGuard guard(this, pOwner);
	auto const pBullet = pBulletExt ? pBulletExt->OwnerObject() : nullptr;

	if (pBulletExt && pBulletExt->InterceptorTechnoType)
		this->InterceptBullets(pOwner, pBullet, coords);

	if (pHouse)
	{
		const int createGap = this->CreateGap;

		if (createGap > 0)
		{
			const auto pCurrent = HouseClass::CurrentPlayer;

			if (!pHouse->IsControlledByCurrentPlayer() && !pHouse->IsAlliedWith(pCurrent) && !pCurrent->Defeated && !pCurrent->SpySatActive)
			{
				Sub_4ADEE0(0, 0);
				CellRangeIterator<CellClass>{}(CellClass::Coord2Cell(coords), this->CreateGap + 0.5, [](CellClass* pCell) {
						pCell->Flags &= ~CellFlags::Revealed;
						pCell->AltFlags &= ~AltCellFlags::Clear;
						pCell->ShroudCounter = 1;
						pCell->GapsCoveringThisCell = 0;
						return true;
				});
				Sub_4ADCD0(0, 0);
				pCurrent->Visionary = 0;
				MapClass::Instance.sub_657CE0();
				MapClass::Instance.MarkNeedsRedraw(GScreenClass::RedrawMode::All);
			}
		}
		else if (createGap < 0)
		{
			for (const auto pOtherHouse : HouseClass::Array)
			{
				if (!pHouse->IsAlliedWith(pOtherHouse) && !pOtherHouse->Defeated && !pOtherHouse->SpySatActive)
					MapClass::Instance.Reshroud(pOtherHouse);
			}
		}

		const int reveal = this->Reveal;

		if (reveal > 0)
		{
			const auto pCurrent = HouseClass::CurrentPlayer;

			if ((pHouse->IsControlledByCurrentPlayer() || pHouse->IsAlliedWith(pCurrent)) && !pCurrent->Defeated && !pCurrent->Visionary)
			{
				Sub_4ADEE0(0, 0);
				MapClass::Instance.RevealArea2(const_cast<CoordStruct*>(&coords), reveal, pHouse, 0, 0, 0, 1, 0);
				Sub_4ADCD0(0, 0);
				MapClass::Instance.sub_657CE0();
				MapClass::Instance.MarkNeedsRedraw(GScreenClass::RedrawMode::All);
			}
		}
		else if (reveal < 0)
		{
			MapClass::Instance.Reveal(pHouse);
		}

		if (this->TransactMoney)
		{
			pHouse->TransactMoney(this->TransactMoney);

			if (this->TransactMoney_Display)
			{
				auto displayCoords = this->TransactMoney_Display_AtFirer ? (pOwner ? pOwner->Location : coords) : coords;
				FlyingStrings::AddMoneyString(this->TransactMoney, nullptr, pHouse, this->TransactMoney_Display_Houses, displayCoords, this->TransactMoney_Display_Offset);
			}
		}

		if (this->SpawnsCrate_Types.size() > 0)
		{
			const int index = GeneralUtils::ChooseOneWeighted(ScenarioClass::Instance->Random.RandomDouble(), &this->SpawnsCrate_Weights);

			if (index < static_cast<int>(this->SpawnsCrate_Types.size()))
				MapClass::Instance.PlacePowerupCrate(CellClass::Coord2Cell(coords), this->SpawnsCrate_Types.at(index));
		}

		for (const int swIdx : this->LaunchSW)
		{
			if (const auto pSuper = pHouse->Supers.GetItem(swIdx))
			{
				const auto pSWExt = SWTypeExt::Fetch(pSuper->Type);
				const auto cell = CellClass::Coord2Cell(coords);

				if (pHouse->CanTransactMoney(pSWExt->Money_Amount) && (!this->LaunchSW_RealLaunch || (pSuper->IsPresent && pSuper->IsReady && !pSuper->IsSuspended)))
				{
					if ((this->LaunchSW_IgnoreInhibitors || !pSWExt->HasInhibitor(pHouse, cell))
					&& (this->LaunchSW_IgnoreDesignators || pSWExt->HasDesignator(pHouse, cell)))
					{
						if (this->LaunchSW_DisplayMoney && pSWExt->Money_Amount != 0)
							FlyingStrings::AddMoneyString(pSWExt->Money_Amount, nullptr, pHouse, this->LaunchSW_DisplayMoney_Houses, coords, this->LaunchSW_DisplayMoney_Offset);

						const int oldstart = pSuper->RechargeTimer.StartTime;
						const int oldleft = pSuper->RechargeTimer.TimeLeft;
						// If you don't set it ready, NewSWType::Active will give false in Ares if RealLaunch=false
						// and therefore it will reuse the vanilla routine, which will crash inside of it
						pSuper->SetReadiness(true);
						// TODO: Can we use ClickFire instead of Launch?
						pSuper->Launch(cell, pHouse->IsCurrentPlayer());
						pSuper->Reset();

						if (!this->LaunchSW_RealLaunch)
						{
							pSuper->RechargeTimer.StartTime = oldstart;
							pSuper->RechargeTimer.TimeLeft = oldleft;
						}
					}
				}
			}
		}
	}

	this->Crit_Active = false;

	if (!this->ApplyPerTargetEffectsOnDetonate.Get(RulesExt::Global()->ApplyPerTargetEffectsOnDetonate))
		return;

	this->Crit_CurrentChance = this->GetCritChance(pOwner);

	if (this->PossibleCellSpreadDetonate || this->Crit_CurrentChance > 0.0)
	{
		if (!this->Crit_ApplyChancePerTarget.Get(RulesExt::Global()->Crit_ApplyChancePerTarget))
			this->Crit_RandomBuffer = ScenarioClass::Instance->Random.RandomDouble();

		if (!this->ReturnWarhead_ApplyChancePerTarget.Get(RulesExt::Global()->ReturnWarhead_ApplyChancePerTarget))
			this->ReturnWarhead_RandomBuffer = ScenarioClass::Instance->Random.RandomDouble();

		if (this->Crit_ActiveChanceAnims.size() > 0 && this->Crit_CurrentChance > 0.0)
			AnimExt::CreateRandomAnim(Crit_ActiveChanceAnims, coords, pOwner, pHouse, true);

		const int damage = pBullet ? pBullet->Health : 0;
		const bool bulletWasIntercepted = pBulletExt && (pBulletExt->InterceptedStatus & InterceptedStatus::Intercepted);

		if (const float cellSpread = this->OwnerObject()->CellSpread)
		{
			auto const items = Helpers::Alex::getCellSpreadItemsExt(coords, cellSpread, true, this->CellSpread_Cylinder);

			for (auto const pTarget : items)
				this->DetonateOnOneUnit(pHouse, pTarget, coords, damage, pOwner, pBulletExt, bulletWasIntercepted);
		}
		else if (pBullet)
		{
			if (const auto pTarget = abstract_cast<TechnoClass*>(pBullet->Target))
			{
				// Jun 2, 2024 - Starkku: We should only detonate on the target if the bullet, at the moment of detonation is within acceptable distance of the target.
				// Ares uses 64 leptons / quarter of a cell as a tolerance, so for sake of consistency we're gonna do the same here.
				if (pBullet->DistanceFrom(pTarget) <= 64.0) // Unsorted::LeptonsPerCell / 4.0
					this->DetonateOnOneUnit(pHouse, pTarget, coords, damage, pOwner, pBulletExt, bulletWasIntercepted);
			}
		}
		else if (auto const pTarget = this->DamageAreaTarget)
		{
			if (coords.DistanceFromSquared(pTarget->GetCoords()) <= 4096.0) // (Unsorted::LeptonsPerCell / 4.0) * (Unsorted::LeptonsPerCell / 4.0)
				this->DetonateOnOneUnit(pHouse, pTarget, coords, damage, pOwner, pBulletExt, bulletWasIntercepted);
		}
	}
}

void WarheadTypeExt::DetonateOnOneUnit(HouseClass* pHouse, TechnoClass* pTarget, const CoordStruct& coords, int damage, TechnoClass* pOwner, BulletExt* pBulletExt, bool bulletWasIntercepted, int distance)
{
	if (!pTarget || pTarget->InLimbo || !pTarget->IsAlive || pTarget->Health <= 0 || pTarget->IsSinking || pTarget->IsBeingWarpedOut())
		return;

	if (!this->CanTargetHouse(pHouse, pTarget) || !this->CanAffectTarget(pTarget))
		return;

	// Put these at first since they can change the target's house
	if (this->RemoveMindControl)
		pHouse = this->ApplyRemoveMindControl(pHouse, pTarget);

	if (this->ChangeOwner)
		this->ApplyOwnerChange(pHouse, pTarget);

	// These can change the target's techno types
	if (this->Convert_Pairs.size() > 0)
		this->ApplyConvert(pHouse, pTarget);

	if (this->BuildingSell || this->BuildingUndeploy)
		this->ApplyBuildingUndeploy(pTarget);

	// Other one time effects
	if (this->Ammo != 0)
		this->ApplyAmmoModifier(pTarget);

	if (this->RemoveDisguise)
		this->ApplyRemoveDisguise(pTarget);

	if (this->ReverseEngineer)
		this->ApplyReverseEngineer(pHouse, pTarget);

	if (this->ReturnWarhead && pOwner)
		this->ApplyReturnWarhead(pHouse, pTarget, pOwner);

	if (this->PenetratesTransport_Level > 0 && damage)
		this->ApplyPenetratesTransport(pTarget, pOwner, pHouse, coords, damage, distance);

	if (this->Taunt && pOwner && !TechnoExt::DriverKilled(pTarget))
		pTarget->Override_Mission(Mission::Attack, pOwner, nullptr);

	if (this->Webby)
		this->ApplyWebby(pTarget);

	if (this->IvanBomb_Detonate)
		this->IvanBombDetonate(pOwner, pTarget);

	// This might change the target's armor type
	this->ApplyShieldModifiers(pTarget);

	// Put AE behind others but before Crit
	if (this->AttachEffects.AttachTypes.size() > 0 || this->AttachEffects.RemoveTypes.size() > 0 || this->AttachEffects.RemoveGroups.size() > 0)
		this->ApplyAttachEffects(pTarget, pHouse, pOwner);

	// Put Crit at last since it might kill the target
	if (this->Crit_CurrentChance > 0.0 && (!this->Crit_SuppressWhenIntercepted.Get(RulesExt::Global()->Crit_SuppressWhenIntercepted)
		|| !this->ApplyPerTargetEffectsOnDetonate.Get(RulesExt::Global()->ApplyPerTargetEffectsOnDetonate) || !bulletWasIntercepted))
	{
		this->ApplyCrit(pHouse, pTarget, pOwner, pBulletExt);
	}

#ifdef LOCO_TEST_WARHEADS
	if (this->InflictLocomotor)
		this->ApplyLocomotorInfliction(pTarget);

	if (this->RemoveInflictedLocomotor)
		this->ApplyLocomotorInflictionReset(pTarget);
#endif

}

void WarheadTypeExt::ApplyReverseEngineer(HouseClass* pHouse, TechnoClass* pTarget)
{
	if (pHouse && !pHouse->Type->MultiplayPassive && AresFunctions::ReverseEngineer)
		AresFunctions::ReverseEngineer(reinterpret_cast<void*>(pHouse->unknown_16084), pTarget->GetTechnoType());
}

void WarheadTypeExt::ApplyBuildingUndeploy(TechnoClass* pTarget)
{
	const auto pBuilding = abstract_cast<BuildingClass*, true>(pTarget);

	if (!pBuilding)
		return;

	// Higher priority for selling
	if (this->BuildingSell)
	{
		if ((pBuilding->CanBeSold() && !pBuilding->IsStrange()) || this->BuildingSell_IgnoreUnsellable)
		{
			pBuilding->SetArchiveTarget(nullptr); // Reset to ensure it must to be sold
			pBuilding->Sell(1);
		}

		return;
	}

	// CanBeSold() will also check this
	const auto mission = pBuilding->CurrentMission;

	if (mission == Mission::Construction || mission == Mission::Selling)
		return;

	const auto pType = pBuilding->Type;

	if (!pType->UndeploysInto || (pType->ConstructionYard && !GameModeOptionsClass::Instance.MCVRedeploy))
		return;

	auto cell = pBuilding->GetMapCoords();
	const auto width = pType->GetFoundationWidth();
	const auto height = pType->GetFoundationHeight(false);

	// Offset of undeployment on large-scale buildings
	if (width > 2 || height > 2)
		cell += CellStruct { 1, 1 };

	if (this->BuildingUndeploy_Leave)
	{
		const auto pHouse = pBuilding->Owner;
		const auto pItems = Helpers::Alex::getCellSpreadItems(pBuilding->GetCoords(), 20);

		// Divide the surrounding units into 16 directions and record their costs
		int record[16] = {0};

		for (const auto& pItem : pItems)
		{
			// Only armed units that are not considered allies will be recorded
			if ((!pHouse || !pHouse->IsAlliedWith(pItem)) && pItem->IsArmed())
				record[pBuilding->GetTargetDirection(pItem).GetValue<4>()] += pItem->GetTechnoType()->Cost;
		}

		int costs = 0;
		int dir = 0;

		// Starting from 16, prevent negative numbers
		for (int i = 16; i < 32; ++i)
		{
			int newCosts = 0;

			// Assign weights to values in the direction
			// The highest value being 8 times in the positive direction
			// And the lowest value being 0 times in the opposite direction
			// The greater difference between positive direction to both sides, the lower value it is
			for (int j = -7; j < 8; ++j)
				newCosts += ((8 - std::abs(j)) * record[(i + j) & 15]);

			// Record the direction with the highest weight
			if (newCosts > costs)
			{
				dir = (i - 16);
				costs = newCosts;
			}
		}

		// If there is no threat in the surrounding area, randomly select one side
		if (!costs)
			dir = ScenarioClass::Instance->Random.RandomRanged(0, 15);

		// Reverse the direction and convert it into radians
		const double radian = -(((dir - 4) / 16.0) * Math::TwoPi);

		// Base on a location about 14 grids away
		cell.X -= static_cast<short>(14 * cos(radian));
		cell.Y += static_cast<short>(14 * sin(radian));

		// Find a location where the conyard can be deployed
		const auto newCell = MapClass::Instance.NearByLocation(cell, pType->UndeploysInto->SpeedType, -1, pType->UndeploysInto->MovementZone,
			false, (width + 2), (height + 2), false, false, false, false, CellStruct::Empty, false, false);

		// If it can find a more suitable location, go to the new one
		if (newCell != CellStruct::Empty)
			cell = newCell;
	}

	if (const auto pCell = MapClass::Instance.TryGetCellAt(cell))
		pBuilding->SetArchiveTarget(pCell);

	pBuilding->Sell(1);
}

void WarheadTypeExt::ApplyShieldModifiers(TechnoClass* pTarget)
{
	auto const pTargetExt = TechnoExt::Fetch(pTarget);
	auto& pShield = pTargetExt->Shield;
	int shieldIndex = -1;
	double ratio = 1.0;

	// Remove shield.
	if (pShield)
	{
		const auto shieldType = pShield->GetType();
		shieldIndex = this->Shield_RemoveTypes.IndexOf(shieldType);

		if (shieldIndex >= 0 || this->Shield_RemoveAll)
		{
			ratio = pShield->GetHealthRatio();
			pTargetExt->CurrentShieldType = nullptr;
			pShield->KillAnim();
			pShield = nullptr;
		}
	}

	// Attach shield.
	if (this->Shield_AttachTypes.size() > 0)
	{
		ShieldTypeClass* shieldType = nullptr;

		if (this->Shield_ReplaceOnly)
		{
			if (shieldIndex >= 0)
				shieldType = this->Shield_AttachTypes[Math::min(shieldIndex, (signed)this->Shield_AttachTypes.size() - 1)];
			else if (this->Shield_RemoveAll)
				shieldType = this->Shield_AttachTypes[0];
		}
		else
		{
			shieldType = this->Shield_AttachTypes[0];
		}

		if (shieldType)
		{
			if (shieldType->Strength > 0
				&& (!pShield
					|| (this->Shield_ReplaceNonRespawning
						&& pShield->IsBrokenAndNonRespawning()
						&& pShield->GetFramesSinceLastBroken() >= this->Shield_MinimumReplaceDelay)))
			{
				pTargetExt->CurrentShieldType = shieldType;
				pShield = std::make_unique<ShieldClass>(pTarget, true);
				pShield->UpdateTint();

				if (this->Shield_ReplaceOnly && this->Shield_InheritStateOnReplace)
				{
					pShield->SetHP((int)(shieldType->Strength * ratio));
					// Value doesn't matter here, it's just for restarting timer
					pShield->SetRespawn(0, shieldType->Respawn, shieldType->Respawn_Rate,
						shieldType->Respawn_RestartInCombat, -1, true, shieldType->Respawn_Anim);
					pShield->SetSelfHealing(0, shieldType->SelfHealing, shieldType->SelfHealing_Rate,
						shieldType->SelfHealing_RestartInCombat, -1, true);
				}
			}
		}
	}

	// Apply other modifiers.
	if (pShield)
	{
		const auto shieldType = pShield->GetType();

		auto isShieldTypeEligible = [pTargetExt, shieldType](Iterator<ShieldTypeClass*> pShieldTypeList) -> bool
			{
				return !(pShieldTypeList.size() > 0 && !pShieldTypeList.contains(shieldType));
			};

		if (this->Shield_Break && pShield->IsActive() && isShieldTypeEligible(this->Shield_Break_Types.GetElements(this->Shield_AffectTypes)))
			pShield->BreakShield(this->Shield_BreakAnim, this->Shield_BreakWeapon);

		if ((this->Shield_Respawn_Duration > 0 || this->Shield_Respawn_RestartTimer) && isShieldTypeEligible(this->Shield_Respawn_Types.GetElements(this->Shield_AffectTypes)))
		{
			const double amount = this->Shield_Respawn_Amount.Get(shieldType->Respawn);

			pShield->SetRespawn(this->Shield_Respawn_Duration, amount, this->Shield_Respawn_Rate,
				this->Shield_Respawn_RestartInCombat.Get(shieldType->Respawn_RestartInCombat),
				this->Shield_Respawn_RestartInCombatDelay, this->Shield_Respawn_RestartTimer,
				this->Shield_Respawn_Anim, this->Shield_Respawn_Weapon);
		}

		if ((this->Shield_SelfHealing_Duration > 0 || this->Shield_SelfHealing_RestartTimer) && isShieldTypeEligible(this->Shield_SelfHealing_Types.GetElements(this->Shield_AffectTypes)))
		{
			const double amount = this->Shield_SelfHealing_Amount.Get(shieldType->SelfHealing);

			pShield->SetSelfHealing(this->Shield_SelfHealing_Duration, amount, this->Shield_SelfHealing_Rate,
				this->Shield_SelfHealing_RestartInCombat.Get(shieldType->SelfHealing_RestartInCombat),
				this->Shield_SelfHealing_RestartInCombatDelay, this->Shield_SelfHealing_RestartTimer);
		}
	}
}

void WarheadTypeExt::ApplyRemoveDisguise(TechnoClass* pTarget)
{
	if (pTarget->IsDisguised())
	{
		if (const auto pSpy = specific_cast<InfantryClass*, true>(pTarget))
			pSpy->Disguised = false;
		else if (const auto pMirage = specific_cast<UnitClass*, true>(pTarget))
			pMirage->ClearDisguise();
	}
}

HouseClass* WarheadTypeExt::ApplyRemoveMindControl(HouseClass* pHouse, TechnoClass* pTarget)
{
	if (const auto pController = pTarget->MindControlledBy)
	{
		CaptureManagerExt::FreeUnit(pController->CaptureManager, pTarget, this->RemoveMindControl_Silent.Get(RulesExt::Global()->RemoveMindControl_Silent));
		return pTarget->Owner;
	}

	return pHouse;
}

void WarheadTypeExt::ExtData::ApplyOwnerChange(HouseClass* pHouse, TechnoClass* pTarget)
{
	const bool isMindControl = this->ChangeOwner_SetAsMindControl;
	const auto pType = pTarget->GetTechnoType();
	const bool isImmune = (isMindControl && pType->ImmuneToPsionics) || pTarget->IsMindControlled();

	if (!isImmune)
	{
		pTarget->SetOwningHouse(pHouse, true);

		if (isMindControl)
		{
			pTarget->MindControlledByAUnit = true;

			if (const auto pAnimType = this->ChangeOwner_MindControlAnim.Get())
			{
				CoordStruct location = pTarget->Location;
				const bool isBld = pTarget->What_Am_I() == AbstractType::Building;

				if (isBld)
					location.Z += static_cast<BuildingClass*>(pTarget)->Type->Height * Unsorted::LevelHeight;
				else
					location.Z += pType->MindControlRingOffset;

				if (const auto pOwnerAnim = GameCreate<AnimClass>(pAnimType, location))
				{
					pTarget->MindControlRingAnim = pOwnerAnim;
					pOwnerAnim->SetOwnerObject(pTarget);

					if (isBld)
						pOwnerAnim->ZAdjust = -1024;
				}
			}
		}
	}
}

void WarheadTypeExt::ApplyCrit(HouseClass* pHouse, TechnoClass* pTarget, TechnoClass* pOwner, BulletExt* pBulletExt)
{
	if (this->InApplyCrit)
		return;

	struct InApplyCritGuard
	{
		WarheadTypeExt* P;
		InApplyCritGuard(WarheadTypeExt* p) : P(p) { P->InApplyCrit = true; }
		~InApplyCritGuard() { P->InApplyCrit = false; }
	} guard(this);

	const double dice = this->Crit_ApplyChancePerTarget.Get(RulesExt::Global()->Crit_ApplyChancePerTarget)
		|| !this->ApplyPerTargetEffectsOnDetonate.Get(RulesExt::Global()->ApplyPerTargetEffectsOnDetonate) ? ScenarioClass::Instance->Random.RandomDouble() : this->Crit_RandomBuffer;

	if (this->Crit_CurrentChance < dice)
		return;

	auto const pTargetExt = TechnoExt::Fetch(pTarget);

	if (pTargetExt->TypeExtData->ImmuneToCrit || TechnoExt::HasAdditionalAbility(pTarget, AdditionalAbility::CritImmune))
		return;

	auto const pSld = pTargetExt->Shield.get();

	if (pSld && pSld->IsActive() && pSld->GetType()->ImmuneToCrit)
		return;

	if (!TechnoExt::IsHealthInThreshold(pTarget, this->Crit_AffectsAbovePercent, this->Crit_AffectsBelowPercent))
		return;

	if (pHouse && !EnumFunctions::CanTargetHouse(this->Crit_AffectsHouse, pHouse, pTarget->Owner))
		return;

	if (!EnumFunctions::IsCellEligible(pTarget->GetCell(), this->Crit_AffectsTarget))
		return;

	if (!EnumFunctions::IsTechnoEligible(pTarget, this->Crit_AffectsTarget))
		return;

	this->Crit_Active = true;

	if (this->Crit_AnimOnAffectedTargets.Get(RulesExt::Global()->Crit_AnimOnAffectedTargets) && this->Crit_AnimList.size())
	{
		if (!this->Crit_AnimList_CreateAll.Get(false))
		{
			const int idx = this->OwnerObject()->EMEffect || this->Crit_AnimList_PickRandom.Get(false)
				? ScenarioClass::Instance->Random.RandomRanged(0, this->Crit_AnimList.size() - 1) : 0;

			auto const pAnim = GameCreate<AnimClass>(this->Crit_AnimList[idx], pTarget->Location);
			AnimExt::SetAnimOwnerHouseKind(pAnim, pHouse, nullptr, false, true);
			AnimExt::Fetch(pAnim)->SetInvoker(pOwner, pHouse);
		}
		else
		{
			for (auto const& pType : this->Crit_AnimList)
			{
				auto const pAnim = GameCreate<AnimClass>(pType, pTarget->Location);
				AnimExt::SetAnimOwnerHouseKind(pAnim, pHouse, nullptr, false, true);
				AnimExt::Fetch(pAnim)->SetInvoker(pOwner, pHouse);
			}
		}
	}

	int damage = this->Crit_ExtraDamage.Get();

	if (this->Crit_ExtraDamage_ApplyFirepowerMult.Get(RulesExt::Global()->Crit_ExtraDamage_ApplyFirepowerMult))
	{
		if (pBulletExt)
			damage = static_cast<int>(damage * pBulletExt->FirepowerMult);
		else if (pOwner)
			damage = static_cast<int>(damage * TechnoExt::GetCurrentFirepowerMultiplier(pOwner));
	}

	if (this->Crit_Warhead)
	{
		if (this->Crit_Warhead_FullDetonation)
			WarheadTypeExt::DetonateAt(this->Crit_Warhead, pTarget, pOwner, damage, pHouse);
		else
			this->DamageAreaWithTarget(pTarget->GetCoords(), damage, pOwner, this->Crit_Warhead, true, pHouse, pTarget);
	}
	else
		pTarget->ReceiveDamage(&damage, 0, this->OwnerObject(), pOwner, false, false, pHouse);
}

void WarheadTypeExt::ApplyReturnWarhead(HouseClass* pHouse, TechnoClass* pTarget, TechnoClass* pOwner)
{
	const double dice = this->ReturnWarhead_ApplyChancePerTarget.Get(RulesExt::Global()->ReturnWarhead_ApplyChancePerTarget)
		|| !this->ApplyPerTargetEffectsOnDetonate.Get(RulesExt::Global()->ApplyPerTargetEffectsOnDetonate) ? ScenarioClass::Instance->Random.RandomDouble() : this->ReturnWarhead_RandomBuffer;

	if (this->ReturnWarhead_Chance < dice)
		return;

	if (pHouse && !EnumFunctions::CanTargetHouse(this->ReturnWarhead_AffectsHouse, pHouse, pTarget->Owner))
		return;

	if (!EnumFunctions::IsCellEligible(pTarget->GetCell(), this->ReturnWarhead_AffectsTarget))
		return;

	if (!EnumFunctions::IsTechnoEligible(pTarget, this->ReturnWarhead_AffectsTarget))
		return;

	if (this->ReturnWarhead_FullDetonation)
		WarheadTypeExt::DetonateAt(this->ReturnWarhead, pOwner, pTarget, this->ReturnWarhead_Damage, pTarget->Owner);
	else
		pOwner->ReceiveDamage(&this->ReturnWarhead_Damage, 0, this->ReturnWarhead, pTarget, false, false, pTarget->Owner);
}

void WarheadTypeExt::InterceptBullets(TechnoClass* pOwner, BulletClass* pInterceptor, const CoordStruct& coords)
{
	const double cellSpread = (double)this->OwnerObject()->CellSpread;

	if (cellSpread == 0.0)
	{
		if (const auto pBullet = abstract_cast<BulletClass*>(pInterceptor->Target))
		{
			const auto pBulletExt = BulletExt::Fetch(pBullet);

			if (!pBulletExt->TypeExtData->Interceptable.Get(RulesExt::Global()->ProjectileInterceptable))
				return;

			// 1/8th of a cell as a margin of error if not Inviso interceptor.
			if (pInterceptor->Type->Inviso || pBullet->Location.DistanceFromSquared(coords) <= 1024.0) // (Unsorted::LeptonsPerCell / 8.0) * (Unsorted::LeptonsPerCell / 8.0)
				pBulletExt->InterceptBullet(pOwner, pInterceptor);
		}
	}
	else
	{
		const double cellSpreadSq = cellSpread * cellSpread * 65536; // Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell

		for (const auto& pBullet : BulletClass::Array)
		{
			const auto pBulletExt = BulletExt::Fetch(pBullet);

			// Cells don't know about bullets that may or may not be located on them so it has to be this way.
			if (!pBulletExt->TypeExtData->Interceptable.Get(RulesExt::Global()->ProjectileInterceptable) || pBullet->SpawnNextAnim)
				continue;

			if (pBullet->Location.DistanceFromSquared(coords) <= cellSpreadSq)
				pBulletExt->InterceptBullet(pOwner, pInterceptor);
		}
	}
}

void WarheadTypeExt::ApplyConvert(HouseClass* pHouse, TechnoClass* pTarget)
{
	const auto pTargetFoot = abstract_cast<FootClass*, true>(pTarget);

	if (!pTargetFoot)
		return;

	TypeConvertGroup::Convert(pTargetFoot, this->Convert_Pairs, pHouse);
}

void WarheadTypeExt::ApplyLocomotorInfliction(TechnoClass* pTarget)
{
	auto pTargetFoot = abstract_cast<FootClass*, true>(pTarget);

	if (!pTargetFoot)
		return;

	// same locomotor? no point to change
	CLSID targetCLSID { };
	CLSID inflictCLSID = this->OwnerObject()->Locomotor;
	IPersistPtr pLocoPersist = pTargetFoot->Locomotor;
	if (SUCCEEDED(pLocoPersist->GetClassID(&targetCLSID)) && targetCLSID == inflictCLSID)
		return;

	// prevent endless piggyback
	IPiggybackPtr pTargetPiggy = pTargetFoot->Locomotor;
	if (pTargetPiggy != nullptr && pTargetPiggy->Is_Piggybacking())
		return;

	LocomotionClass::ChangeLocomotorTo(pTargetFoot, inflictCLSID);
}

void WarheadTypeExt::ApplyLocomotorInflictionReset(TechnoClass* pTarget)
{
	auto pTargetFoot = abstract_cast<FootClass*, true>(pTarget);

	if (!pTargetFoot)
		return;

	// remove only specific inflicted locomotor if specified
	CLSID removeCLSID = this->OwnerObject()->Locomotor;
	if (removeCLSID != CLSID())
	{
		CLSID targetCLSID { };
		IPersistPtr pLocoPersist = pTargetFoot->Locomotor;
		if (SUCCEEDED(pLocoPersist->GetClassID(&targetCLSID)) && targetCLSID != removeCLSID)
			return;
	}

	// // we don't want to remove non-ok-to-end locos
	// IPiggybackPtr pTargetPiggy = pTargetFoot->Locomotor;
	// if (pTargetPiggy != nullptr && (!pTargetPiggy->Is_Ok_To_End()))
	// 	return;

	LocomotionClass::End_Piggyback(pTargetFoot->Locomotor);
}

void WarheadTypeExt::ApplyAttachEffects(TechnoClass* pTarget, HouseClass* pInvokerHouse, TechnoClass* pInvoker)
{
	auto const& info = this->AttachEffects;
	AttachEffectClass::Attach(pTarget, pInvokerHouse, pInvoker, this->OwnerObject(), info);
	AttachEffectClass::Detach(pTarget, info);
	AttachEffectClass::DetachByGroups(pTarget, info);
}

double WarheadTypeExt::GetCritChance(TechnoClass* pFirer) const
{
	if (!this->CanCrit)
		return 0.0;

	double critChance = this->Crit_Chance;

	if (!pFirer)
		return critChance;

	auto const pExt = TechnoExt::Fetch(pFirer);

	if (TechnoExt::HasAdditionalAbility(pFirer, AdditionalAbility::CritChance))
		critChance = critChance * Math::max(pExt->TypeExtData->VeteranCritChance.Get(RulesExt::Global()->VeteranCritChance), 0);

	if (!pExt->AE.HasCritModifiers)
		return critChance;

	double extraChance = 0.0;

	for (auto const& attachEffect : pExt->AttachedEffects)
	{
		if (!attachEffect->IsActive())
			continue;

		auto const pType = attachEffect->GetType();

		if (pType->Crit_Multiplier == 1.0 && pType->Crit_ExtraChance == 0.0)
			continue;

		auto const& allowWarheads = pType->Crit_AllowWarheads;
		auto const pObject = this->OwnerObject();

		if (allowWarheads.size() > 0 && !allowWarheads.Contains(pObject))
			continue;

		auto const& disallowWarheads = pType->Crit_DisallowWarheads;

		if (disallowWarheads.size() > 0 && disallowWarheads.Contains(pObject))
			continue;

		critChance = critChance * Math::max(pType->Crit_Multiplier, 0);
		extraChance += pType->Crit_ExtraChance;
	}

	return critChance + extraChance;
}

void WarheadTypeExt::ApplyPenetratesTransport(TechnoClass* pTarget, TechnoClass* pInvoker, HouseClass* pInvokerHouse, const CoordStruct& coords, int damage, int distance)
{
	auto& passengers = pTarget->Passengers;
	auto passenger = passengers.GetFirstPassenger();

	if (!passenger)
		return;

	const auto pTargetTypeExt = TechnoExt::Fetch(pTarget)->TypeExtData;
	const auto pTargetType = pTargetTypeExt->OwnerObject();

	if (this->PenetratesTransport_Level <= pTargetTypeExt->PenetratesTransport_Level.Get(RulesExt::Global()->PenetratesTransport_Level))
		return;

	const double passThrough = this->PenetratesTransport_PassThrough * pTargetTypeExt->PenetratesTransport_PassThroughMultiplier;

	if (passThrough < 1.0 && ScenarioClass::Instance->Random.RandomDouble() > passThrough)
		return;

	const double fatalRate = this->PenetratesTransport_FatalRate * pTargetTypeExt->PenetratesTransport_FatalRateMultiplier;
	const bool fatal = fatalRate > 0.0 && ScenarioClass::Instance->Random.RandomDouble() <= fatalRate;
	const auto pTargetFoot = abstract_cast<FootClass*>(pTarget);
	const auto transporterCoords = pTarget->GetCoords();
	const auto pWH = this->OwnerObject();
	bool gunnerRemoved = false;

	if (distance < 0)
		distance = static_cast<int>(coords.DistanceFrom(transporterCoords));

	if (this->PenetratesTransport_DamageAll)
	{
		bool isFirst = true;

		if (fatal)
		{
			while (passenger)
			{
				const auto nextPassenger = abstract_cast<FootClass*>(passenger->NextObject);
				const auto pPassengerTypeExt = TechnoExt::Fetch(passenger)->TypeExtData;
				const auto pPassengerType = pPassengerTypeExt->OwnerObject();

				if (this->PenetratesTransport_Level > pPassengerTypeExt->PenetratesTransport_Level.Get(RulesExt::Global()->PenetratesTransport_Level))
				{
					passenger->SetLocation(transporterCoords);
					int applyDamage = pPassengerType->Strength;

					if (passenger->ReceiveDamage(&applyDamage, distance, pWH, pInvoker, true, true, pInvokerHouse) == DamageState::NowDead
						&& isFirst && pTargetType->Gunner && pTargetFoot)
					{
						pTargetFoot->RemoveGunner(passenger);
						gunnerRemoved = true;
					}
				}

				passenger = nextPassenger;
				isFirst = false;
			}
		}
		else
		{
			const int adjustedDamage = static_cast<int>(std::ceil(damage * this->PenetratesTransport_DamageMultiplier * pTargetTypeExt->PenetratesTransport_DamageMultiplier));

			while (passenger)
			{
				const auto nextPassenger = abstract_cast<FootClass*>(passenger->NextObject);

				if (this->PenetratesTransport_Level > TechnoExt::Fetch(passenger)->TypeExtData->PenetratesTransport_Level.Get(RulesExt::Global()->PenetratesTransport_Level))
				{
					passenger->SetLocation(transporterCoords);
					int applyDamage = adjustedDamage;

					if (passenger->ReceiveDamage(&applyDamage, distance, pWH, pInvoker, false, true, pInvokerHouse) == DamageState::NowDead
						&& isFirst && pTargetType->Gunner && pTargetFoot)
					{
						pTargetFoot->RemoveGunner(passenger);
						gunnerRemoved = true;
					}
				}

				passenger = nextPassenger;
				isFirst = false;
			}
		}
	}
	else
	{
		int poorBastardIdx = ScenarioClass::Instance->Random(0, passengers.NumPassengers - 1);
		const bool isFirst = poorBastardIdx == 0;

		while (poorBastardIdx > 0 && abstract_cast<FootClass*>(passenger->NextObject))
		{
			passenger = static_cast<FootClass*>(passenger->NextObject);
			--poorBastardIdx;
		}

		const auto pPassengerTypeExt = TechnoExt::Fetch(passenger)->TypeExtData;
		const auto pPassengerType = pPassengerTypeExt->OwnerObject();

		if (this->PenetratesTransport_Level <= pPassengerTypeExt->PenetratesTransport_Level.Get(RulesExt::Global()->PenetratesTransport_Level))
			return;

		passenger->SetLocation(transporterCoords);

		if (fatal)
		{
			int applyDamage = pPassengerType->Strength;

			if (passenger->ReceiveDamage(&applyDamage, distance, pWH, pInvoker, true, true, pInvokerHouse) == DamageState::NowDead
				&& isFirst && pTargetType->Gunner && pTargetFoot)
			{
				pTargetFoot->RemoveGunner(passenger);
				gunnerRemoved = true;
			}
		}
		else
		{
			int adjustedDamage = static_cast<int>(std::ceil(damage * this->PenetratesTransport_DamageMultiplier * pTargetTypeExt->PenetratesTransport_DamageMultiplier));

			if (passenger->ReceiveDamage(&adjustedDamage, distance, pWH, pInvoker, false, true, pInvokerHouse) == DamageState::NowDead
				&& isFirst && pTargetType->Gunner && pTargetFoot)
			{
				pTargetFoot->RemoveGunner(passenger);
				gunnerRemoved = true;
			}
		}
	}

	passenger = passengers.GetFirstPassenger();

	if (passenger)
	{
		if (gunnerRemoved)
			pTargetFoot->ReceiveGunner(passenger);
	}
	else
	{
		const int cleanSound = this->PenetratesTransport_CleanSound;

		if (cleanSound != -1)
			VocClass::PlayAt(cleanSound, transporterCoords);
	}
}

void WarheadTypeExt::ExtData::ApplyAmmoModifier(TechnoClass* pTarget)
{
	const int maxAmmo = pTarget->GetTechnoType()->Ammo;
	int newCurrentAmmo = this->Ammo + pTarget->Ammo;

	newCurrentAmmo = newCurrentAmmo < 0 ? 0 : newCurrentAmmo;
	pTarget->Ammo = newCurrentAmmo > maxAmmo ? maxAmmo : newCurrentAmmo;
}

void WarheadTypeExt::ApplyWebby(TechnoClass* pTarget)
{
	auto const pInf = abstract_cast<InfantryClass*, true>(pTarget);
	if (!pInf || this->Webby_Duration <= 0)
		return;

	auto const pTypeExt = TechnoTypeExt::Fetch(pInf->Type);
	if (pTypeExt->ImmuneToWeb.Get() || pTypeExt->Webby_Modifier <= 0.0)
		return;

	auto const pExt = TechnoExt::Fetch(pInf);

	if (!pExt->WebbyAnim && (this->Webby_Anims.size() > 0 || pTypeExt->Webby_Anims.size() > 0))
	{
		bool hasCustomAnims = pTypeExt->Webby_Anims.size() > 0;
		int max = hasCustomAnims ? pTypeExt->Webby_Anims.size() - 1 : this->Webby_Anims.size() - 1;
		int selectedIndex = ScenarioClass::Instance->Random.RandomRanged(0, max);
		auto const pAnimType = hasCustomAnims ? pTypeExt->Webby_Anims[selectedIndex] : this->Webby_Anims[selectedIndex];
		auto const pAnim = GameCreate<AnimClass>(pAnimType, pInf->Location, 0, 1, 0x600, 0, false);

		if (pAnim)
		{
			pExt->WebbyAnim = pAnim;
			pExt->WebbyAnim->SetOwnerObject(pInf);
		}
	}

	int duration = this->Webby_Duration.Get();
	int durationVariation = pTypeExt->Webby_DurationVariation.Get(this->Webby_DurationVariation.Get());
	durationVariation = durationVariation < 0 ? 0 : durationVariation;
	int minDuration = duration - durationVariation;
	minDuration = minDuration <= 0 ? 0 : minDuration;
	int maxDuration = duration + durationVariation;

	duration = ScenarioClass::Instance->Random.RandomRanged(minDuration, maxDuration);

	if (pTypeExt->Webby_Modifier != 1.0)
		duration = static_cast<int>(duration * pTypeExt->Webby_Modifier);

	int cap = this->Webby_Cap;
	int webbyCountDown = pExt->WebbyDurationTimer.GetTimeLeft();

	if (cap == 0)
	{
		// Makes this Web effect stackable, but uncapped
		duration += webbyCountDown;
	}
	else if (cap > 0)
	{
		if (webbyCountDown > cap)
		{
			// If current duration effect is greater than the new attempt don't change the values
			duration = webbyCountDown;
		}
		else
		{
			// Makes this Web effect stackable, but capped
			duration += webbyCountDown;
			duration = duration > cap ? cap : duration;
		}
	}
	else
	{
		// Cap=-1 case: The target’s Web counter is set to this absolute number of frames specified by Web.Duration, unless the target’s Web counter is already greater than this
		if (webbyCountDown > duration)
			duration = webbyCountDown;
	}

	pExt->WebbyLastTarget = pInf->Target;
	pExt->WebbyLastMission = pInf->CurrentMission;

	pExt->WebbyDurationTimer.Start(duration);

	if (pInf->Locomotor && pInf->Locomotor->Is_Moving())
		pInf->Locomotor->Stop_Moving();

	pInf->ParalysisTimer.Start(duration);

	if (auto pTag = pInf->AttachedTag)
		pTag->RaiseEvent((TriggerEvent)PhobosTriggerEvent::AttachedIsUnderWebby, pInf, CellStruct::Empty);
}

void WarheadTypeExt::ExtData::IvanBombDetonate(TechnoClass* pOwner, TechnoClass* pTarget)
{
	const auto& affectTypes = this->IvanBomb_Detonate_AffectTypes;
	const bool sameInvokerOnly = this->IvanBomb_Detonate_SameInvokerOnly;

	auto needsDetonate = [&](BombClass* pBomb)
	{
		// TODO: handle the case when the owner of IvanBomb is dead
		if (pBomb && (affectTypes.empty() || (pBomb->Owner && affectTypes.Contains(pBomb->Owner->GetTechnoType()))))
		{
			if (!sameInvokerOnly || (pOwner && pBomb->Owner == pOwner))
				pBomb->DetonationFrame = Unsorted::CurrentFrame;
		}
	};

	needsDetonate(pTarget->AttachedBomb);

	if (this->IvanBomb_Detonate_PenetratesTransport)
	{
		for (auto pPassenger = pTarget->Passengers.GetFirstPassenger(); pPassenger; pPassenger = abstract_cast<FootClass*>(pPassenger->NextObject))
		{
			needsDetonate(pPassenger->AttachedBomb);
		}
	}

	if (this->IvanBomb_Detonate_PenetratesGarrison && pTarget->WhatAmI() == AbstractType::Building)
	{
		const auto pTargetBuilding = static_cast<BuildingClass*>(pTarget);

		for (const auto pOccupant : pTargetBuilding->Occupants)
		{
			needsDetonate(pOccupant->AttachedBomb);
		}
	}

	if (this->IvanBomb_Detonate_AffectsParasite && (pTarget->AbstractFlags & AbstractFlags::Foot) != AbstractFlags::None)
	{
		if (const auto pParasite = static_cast<FootClass*>(pTarget)->ParasiteEatingMe)
			needsDetonate(pParasite->AttachedBomb);
	}
}
