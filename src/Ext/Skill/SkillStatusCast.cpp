#include "SkillStatusInternal.h"

using namespace SkillStatusDetail;

AbstractClass* SkillStatus::ResolveEffectTarget(const SkillTypeData* data, TargetClass target, CellStruct cell)
{
	if (!data || !this->pTechno)
	{
		return nullptr;
	}

	if (data->Type == SkillType::Target)
	{
		AbstractClass* pTarget = target.As_Object();
		if (!pTarget && (data->AllowGround || target.As_Cell() != nullptr))
		{
			pTarget = MapClass::Instance.GetCellAt(cell);
		}
		return pTarget;
	}

	return this->pTechno;
}

bool SkillStatus::ResolveAutoWeaponOrigin(const SkillEffectSettings& cfg,
	CoordStruct& outFireFLH, CoordStruct& outSourcePos) const
{
	outFireFLH = cfg.Weapon.FireFLH;
	outSourcePos = CoordStruct::Empty;
	TechnoClass* techno = const_cast<SkillStatus*>(this)->pTechno;
	if (cfg.Weapon.FireFLHSpecified || !techno)
	{
		return false;
	}

	const int slotIndex = std::max(0,
		(this->Pending.Active ? this->Pending.Ctx.Slot : this->Ctx.Slot));

	// 1. Occupy MuzzleFlash[0..9] on garrisonable / occupiable buildings
	if (BuildingClass* bld = abstract_cast<BuildingClass*>(techno))
	{
		if (BuildingTypeClass* bType = bld->Type)
		{
			if ((bType->CanBeOccupied || bType->MaxNumberOccupants > 0)
				&& bld->Occupants.Count > 0)
			{
				const int maxSlots = std::clamp(
					bType->MaxNumberOccupants > 0 ? bType->MaxNumberOccupants : 10,
					1, 10);
				const Point2D px = bType->MuzzleFlash[slotIndex % maxSlots];
				if (px.X != 0 || px.Y != 0 || bType->CanBeOccupied)
				{
					const Point2D lep = ConvertPixelOffsetToLepton(px);
					CoordStruct world = bld->GetRenderCoords();
					world.X += lep.X;
					world.Y += lep.Y;
					outFireFLH = CoordStruct::Empty;
					outSourcePos = world;
					return true;
				}
			}
		}
	}

	// 2. TechnoType AlternativeFLH[0..4] (AlternateFLH0..4)
	if (TechnoTypeClass* tType = techno->GetTechnoType())
	{
		if (slotIndex < 5 && (tType->AlternativeFLH[slotIndex] != CoordStruct::Empty))
		{
			outFireFLH = tType->AlternativeFLH[slotIndex];
			return true;
		}
		CoordStruct validAlt[5]{};
		int validCount = 0;
		for (int i = 0; i < 5; ++i)
		{
			if ((tType->AlternativeFLH[i] != CoordStruct::Empty))
			{
				validAlt[validCount++] = tType->AlternativeFLH[i];
			}
		}
		if (validCount > 0)
		{
			outFireFLH = validAlt[slotIndex % validCount];
			return true;
		}
	}

	// 3. Primary / Secondary weapon FLH (or building PrimaryFirePixelOffset)
	if (slotIndex % 2 == 1)
	{
		if (WeaponStruct* secondary = techno->GetWeapon(1))
		{
			if (secondary->WeaponType && (secondary->FLH != CoordStruct::Empty))
			{
				outFireFLH = secondary->FLH;
				return true;
			}
		}
	}
	if (WeaponStruct* primary = techno->GetWeapon(0))
	{
		if ((primary->FLH != CoordStruct::Empty))
		{
			outFireFLH = primary->FLH;
			return true;
		}
	}
	if (BuildingClass* bld = abstract_cast<BuildingClass*>(techno))
	{
		if (BuildingTypeClass* bType = bld->Type)
		{
			const Point2D px = bType->PrimaryFirePixelOffset;
			if ((px.X != 0xFFFF || px.Y != 0xFFFF) && (px.X != 0 || px.Y != 0))
			{
				const Point2D lep = ConvertPixelOffsetToLepton(px);
				CoordStruct world = bld->GetRenderCoords();
				world.X += lep.X;
				world.Y += lep.Y;
				outFireFLH = CoordStruct::Empty;
				outSourcePos = world;
				return true;
			}
		}
	}
	return false;
}

void SkillStatus::ApplyWeaponEffect(const SkillTypeData* data, WeaponTypeClass* weapon,
	TargetClass target, CellStruct cell, const SkillEffectSettings& settings)
{
	if (!data || !weapon || !this->pTechno)
	{
		return;
	}

	const SkillEffectSettings& cfg = settings;
	AbstractClass* pTarget = this->ResolveEffectTarget(data, target, cell);
	if (!pTarget)
	{
		return;
	}
	if (TechnoClass* targetTechno = abstract_cast<TechnoClass*>(pTarget);
		targetTechno && targetTechno != this->pTechno
		&& data->Type == SkillType::Target
		&& !this->IsManualForceFireActive()
		&& !this->IsValidTarget(data->Id, targetTechno))
	{
		return;
	}

	AbstractClass* pFireTarget = pTarget;
	bool canFire = true;
	CoordStruct sourcePos{};
	bool hasRecordedSource = false;
	CoordStruct fireBase{};
	CellStruct targetFlhCell = CellStruct::Empty;

	if (data->UseRecordedPoint && this->ActiveRecordedPoint.Valid)
	{
		if (this->ActiveRecordedPoint.IsObject)
		{
			ObjectClass* sourceObject = abstract_cast<ObjectClass*>(
				this->ActiveRecordedPoint.Target.As_Object());
			if (!sourceObject || !sourceObject->IsAlive || sourceObject->InLimbo)
			{
				return;
			}
			fireBase = sourceObject->GetCoords();
		}
		else
		{
			CellClass* sourceCell = MapClass::Instance.TryGetCellAt(
				this->ActiveRecordedPoint.Cell);
			if (!sourceCell)
			{
				return;
			}
			fireBase = sourceCell->GetCoordsWithBridge();
		}
		hasRecordedSource = true;
		CoordStruct fireFLH = cfg.Weapon.FireFLH;
		if ((fireFLH != CoordStruct::Empty))
		{
			const DirStruct dir = Point2Dir(fireBase, pTarget->GetCoords());
			sourcePos = GetFLHAbsoluteCoords(fireBase, fireFLH, dir);
		}
		else
		{
			sourcePos = fireBase;
		}
	}

	if (cfg.Weapon.TargetType == SkillEffectTargetType::Self)
	{
		pFireTarget = this->pTechno;
	}
	else if (cfg.Weapon.FireToTarget)
	{
		pFireTarget = this->pTechno->Target;
		if (!pFireTarget)
		{
			canFire = false;
		}
	}
	else if (CoordStruct targetFLH = cfg.Weapon.TargetFLH; (targetFLH != CoordStruct::Empty))
	{
		const CoordStruct base = pTarget->GetCoords();
		const DirStruct dir = Point2Dir(
			hasRecordedSource ? fireBase : this->pTechno->GetCoords(), base);
		const CoordStruct targetPos = GetFLHAbsoluteCoords(base, targetFLH, dir);
		targetFlhCell = CellClass::Coord2Cell(targetPos);
		pFireTarget = MapClass::Instance.TryGetCellAt(targetFlhCell);
		if (!pFireTarget)
		{
			canFire = false;
		}
	}

	if (canFire && pFireTarget)
	{
		CoordStruct resolvedFireFLH = cfg.Weapon.FireFLH;
		if (!hasRecordedSource)
		{
			CoordStruct autoSourcePos = CoordStruct::Empty;
			this->ResolveAutoWeaponOrigin(cfg, resolvedFireFLH, autoSourcePos);
			if ((autoSourcePos != CoordStruct::Empty))
			{
				sourcePos = autoSourcePos;
			}
		}
		SkillWeaponFire::FireCustomWeapon(this->pTechno, pFireTarget, this->pTechno->Owner,
			weapon, resolvedFireFLH, !cfg.Weapon.IsOnTurret, sourcePos);
	}
}


bool SkillStatus::CanSpawnAt(const SkillTypeData* data, const CellStruct& cell,
	bool previewTerrain)
{
	if (!data)
	{
		return true;
	}

	BuildingTypeClass* placementBuildingType =
		ResolveSkillPlacementBuildingType(data, this->pTechno);
	if (!placementBuildingType && data->SpawnType.empty())
	{
		return true;
	}

	TechnoTypeClass* type = placementBuildingType
		? static_cast<TechnoTypeClass*>(placementBuildingType)
		: TechnoTypeClass::Find(data->SpawnType.c_str());
	if (!type)
	{
		return false;
	}

	CellStruct placementCell = cell;
	CellClass* pCell = nullptr;
	if (type->WhatAmI() == AbstractType::BuildingType)
	{
		BuildingTypeClass* buildingType = static_cast<BuildingTypeClass*>(type);
		const FoundationTerrainMode terrainMode = previewTerrain
			? ResolveSkillPreviewTerrainMode(data)
			: data->Cast.SpawnOnTerrains;
		placementCell = PlacementManager::GetBuildingAnchor(buildingType, cell);
		pCell = MapClass::Instance.TryGetCellAt(placementCell);
		if (!pCell)
		{
			return false;
		}
		FoundationPreview preview{};
		if (!PlacementManager::PreviewFoundation(buildingType,
			pCell->GetCoordsWithBridge(), nullptr, preview,
			terrainMode))
		{
			return false;
		}
		for (const CellStruct& footprintCell : preview.Cells)
		{
			if (!IsLandAllowed(data, footprintCell))
			{
				return false;
			}
		}
		if (!preview.TerrainOrOverlayCells.empty()
			|| (!data->Cast.KillOccupying && !preview.BuildingCells.empty()))
		{
			return false;
		}
		return true;
	}

	return MapClass::Instance.TryGetCellAt(cell) != nullptr;
}
void SkillStatus::ApplySpawnType(const SkillTypeData* data, const std::string& spawnType,
	const std::vector<std::string>& attachEffects, CellStruct cell, bool consumeReady,
	Mission forceMission, bool killOccupying, FoundationTerrainMode terrainMode)
{

	if (!data || spawnType.empty() || !this->pTechno || !this->pTechno->Owner)
	{
		return;
	}

	if (this->IsReadyNextBlocked(data->Id))
	{
		return;
	}

	TechnoTypeClass* type = TechnoTypeClass::Find(spawnType.c_str());
	if (!type)
	{
		return;
	}

	CellStruct placementCell = cell;
	if (type->WhatAmI() == AbstractType::BuildingType)
	{
		placementCell = PlacementManager::GetBuildingAnchor(
			static_cast<BuildingTypeClass*>(type), cell);
	}

	CellClass* pCell = MapClass::Instance.TryGetCellAt(placementCell);
	if (!pCell)
	{
		return;
	}

	if (type->WhatAmI() == AbstractType::BuildingType)
	{
		FoundationPreview preview{};
		if (!PlacementManager::PreviewFoundation(
			static_cast<BuildingTypeClass*>(type),
			pCell->GetCoordsWithBridge(), nullptr, preview, terrainMode))
		{
			return;
		}
		for (const CellStruct& footprintCell : preview.Cells)
		{
			if (!IsLandAllowed(data, footprintCell))
			{
				return;
			}
		}
		if (!preview.TerrainOrOverlayCells.empty()
			|| (!killOccupying && !preview.BuildingCells.empty()))
		{

			return;
		}
	}

	bool deferred = false;
	TechnoClass* spawned = CreateAndPutTechno(
		type, this->pTechno->Owner, pCell->GetCoordsWithBridge(), pCell,
		false, killOccupying, nullptr, &deferred, &placementCell,
		false, data->Cast.PlacementWaitFrames);
	if (!spawned)
	{

		return;
	}

	if (forceMission != Mission::None
		&& !abstract_cast<BuildingClass*>(spawned))
	{
		spawned->QueueMission(forceMission, false);
	}

	if (!attachEffects.empty())
	{
		SkillPhobosAE::Attach(spawned, attachEffects, this->pTechno, this->pTechno->Owner);
	}

	if (deferred)
	{
		// Building delivery is queued; Ready ownership transfers only after
		// PlacementManager confirms the building was actually placed.
		if (consumeReady)
		{
			uint64_t readyOwner = 0;
			if (this->ReadyTicket.TryConsumeOnce(
				data->Id, this->HasReadyNext(data->Id), readyOwner))
			{
				const uint64_t nextSkillId = data->Id;
				if (!PlacementManager::SetCallbacks(
					static_cast<BuildingClass*>(spawned),
					[this, readyOwner, nextSkillId](BuildingClass*)
					{
						this->MarkReadyOwnerConsumed(readyOwner, nextSkillId);
					},
					[](BuildingClass* failed)
					{
						if (failed && failed->InLimbo)
						{
							failed->UnInit();
						}
					}, this->pTechno))
				{
					// No queue entry: do not consume Ready without a placement.
				}
			}
		}
		return;
	}

	if (consumeReady)
	{
		uint64_t readyOwner = 0;
		if (this->ReadyTicket.TryConsumeOnce(
			data->Id, this->HasReadyNext(data->Id), readyOwner))
		{
			this->MarkReadyOwnerConsumed(readyOwner, data->Id);
		}
	}


}

void SkillStatus::InitSpawnTimers(const std::vector<SkillSpawnData>& spawns, std::vector<int>& timers)
{
	timers.resize(spawns.size());
	for (size_t i = 0; i < spawns.size(); ++i)
	{
		timers[i] = spawns[i].Interval;
	}
}

void SkillStatus::TickSpawnTimers(const SkillTypeData* data, const std::vector<SkillSpawnData>& spawns,
	std::vector<int>& timers, CellStruct cell, bool consumeReady, bool killOccupying,
	FoundationTerrainMode terrainMode)
{
	for (size_t i = 0; i < spawns.size() && i < timers.size(); ++i)
	{
		const int interval = spawns[i].Interval;
		if (interval <= 0)
		{
			continue;
		}
		if (--timers[i] <= 0)
		{
			this->ApplySpawnType(data, spawns[i].Type, spawns[i].AttachEffects,
				cell, consumeReady, spawns[i].ForceMission, killOccupying, terrainMode);
			timers[i] = interval;
		}
	}
}

void SkillStatus::ApplyRemoveEffect(const std::string& effect)
{
	if (effect.empty() || !this->pTechno)
	{
		return;
	}
	SkillPhobosAE::DetachByName(this->pTechno, { effect });
}

void SkillStatus::ApplyRemoveEffectsEnd(const SkillStageData& stage)
{
	if (!this->pTechno)
	{
		return;
	}
	for (const SkillChannelAttachData& effect : stage.RemoveEffects)
	{
		if (effect.Interval <= 0 && !effect.SingleEffectList.empty())
		{
			SkillPhobosAE::DetachByName(this->pTechno, effect.SingleEffectList);
		}
	}
}

bool SkillStatus::GrantTech(const std::string& tech, int amount)
{
	if (!this->pTechno || !this->pTechno->Owner || tech.empty() || amount <= 0)
	{
		return false;
	}
	HouseTech* houseTech = HouseTech::Get(this->pTechno->Owner);
	if (!houseTech)
	{
		return false;
	}
	houseTech->Grant(tech, amount);
	return true;
}

bool SkillStatus::RevokeTech(const std::string& tech, int amount)
{
	if (!this->pTechno || !this->pTechno->Owner || tech.empty() || amount <= 0)
	{
		return false;
	}
	HouseTech* houseTech = HouseTech::Get(this->pTechno->Owner);
	if (!houseTech || !houseTech->HasTech(tech))
	{
		return false;
	}
	houseTech->Revoke(tech, amount);
	return true;
}

void SkillStatus::ApplyGrantTechs(const SkillStageData& stage)
{
	auto apply = [&](const std::vector<std::string>& techs,
		const std::vector<int>& stacks, bool grant)
	{
		for (size_t i = 0; i < techs.size(); ++i)
		{
			const int amount = i < stacks.size() ? std::max(1, stacks[i]) : 1;
			if (grant)
			{
				this->GrantTech(techs[i], amount);
			}
			else
			{
				this->RevokeTech(techs[i], amount);
			}
		}
	};
	apply(stage.GrantTechs, stage.GrantTechStacks, true);
	apply(stage.RemoveTechs, stage.RemoveTechStacks, false);
}
void SkillStatus::ApplySpawnEnd(const SkillTypeData* data, const std::vector<SkillSpawnData>& spawns,
	CellStruct cell, bool consumeReady, bool killOccupying,
	FoundationTerrainMode terrainMode)
{
	for (const SkillSpawnData& spawn : spawns)
	{
		if (spawn.Interval <= 0)
		{
			this->ApplySpawnType(data, spawn.Type, spawn.AttachEffects,
				cell, consumeReady, spawn.ForceMission, killOccupying, terrainMode);
		}
	}
}
void SkillStatus::ApplyBuildingEffect(const SkillTypeData* data, const SkillStageData& stage,
	TargetClass target, CellStruct cell)
{
	if (!data || stage.BuildingEffect == SkillBuildingEffect::None
		|| !this->pTechno || !this->pTechno->Owner)
	{
		return;
	}



	BuildingClass* building = abstract_cast<BuildingClass*>(target.As_Object());
	if (!building)
	{
		if (CellClass* pCell = MapClass::Instance.TryGetCellAt(cell))
		{
			building = abstract_cast<BuildingClass*>(pCell->GetContent());
		}
	}
	if (!building || !building->Type || !building->Owner
		|| !this->IsValidTarget(data->Id, building))
	{

		return;
	}

	HouseClass* casterOwner = this->pTechno->Owner;

	switch (stage.BuildingEffect)
	{
	case SkillBuildingEffect::EngineerCapture:
		this->ApplyEngineerBuildingEffect(building, casterOwner);
		break;

	case SkillBuildingEffect::SpyInfiltrate:
		if (!building->Type->Spyable)
		{

			return;
		}
	{
		using InfiltratedByFn = void(__thiscall*)(BuildingClass*, HouseClass*);
		static const auto infiltratedBy =
			reinterpret_cast<InfiltratedByFn>(0x4571E0);
		infiltratedBy(building, casterOwner);

	}
		break;

	default:
		break;
	}
}

void SkillStatus::ApplyEngineerBuildingEffect(BuildingClass* building, HouseClass* newOwner)
{
	if (!building || !building->Type || !building->Owner || !newOwner)
	{

		return;
	}

	const bool neutral = building->Owner->IsNeutral();
	const bool friendly = !neutral
		&& (building->Owner == newOwner
			|| building->Owner->IsAlliedWith(newOwner));


	auto repairBuilding = [&]()
	{
		// Original engineer repair path: same BuildingClass vtable slot used
		// for friendly repair.
		using RepairFn = void(__thiscall*)(BuildingClass*);
		void** vtable = *reinterpret_cast<void***>(building);
		RepairFn repair = reinterpret_cast<RepairFn>(vtable[0x40C / sizeof(void*)]);
		if (!repair)
		{
			return;
		}

		repair(building);
		building->ToggleDamagedAnims(building->Health < building->Type->Strength);
		if (building->Health >= building->Type->Strength)
		{
			for (AnimClass*& fire : building->DamageFireAnims)
			{
				if (fire)
				{
					fire->TimeToDie = true;
				}
			}
			building->RequiresDamageFires = false;

			if (AnimClass* activeTwo = building->GetAnim(BuildingAnimSlot::ActiveTwo))
			{
				activeTwo->TimeToDie = true;
			}

			auto stopParticle = [](ParticleSystemClass*& system)
			{
				if (system)
				{
					system->TimeToDie = true;
				}
			};
			stopParticle(building->DamageParticleSystem);
			stopParticle(building->FireParticleSystem);
			stopParticle(building->SparkParticleSystem);

			if (RulesClass::Instance)
			{
				const CoordStruct& center = building->Location;
				for (AnimClass* anim : AnimClass::Array)
				{
					if (!anim || !anim->Type)
					{
						continue;
					}
					const auto& types = RulesClass::Instance->DamageFireTypes;
					if (std::find(types.begin(), types.end(), anim->Type) == types.end())
					{
						continue;
					}
					const CoordStruct& pos = anim->Location;
					const int dx = pos.X - center.X;
					const int dy = pos.Y - center.Y;
					if (anim->OwnerObject != building && dx * dx + dy * dy > 1024 * 1024)
					{
						continue;
					}
					anim->TimeToDie = true;
				}
			}
		}

	};

	// Friendly and neutral non-capturable buildings are repair targets.
	// Neutral civilian houses are not Capturable, but original engineers
	// still repair them to full health.
	if (friendly || (neutral && !building->Type->Capturable))
	{
		repairBuilding();
		return;
	}

	if (!building->Type->Capturable)
	{
		return;
	}

	building->SetOwningHouse(newOwner, false);
}

void SkillStatus::ApplyOwnershipTransfer(TechnoClass* subject, HouseClass* newOwner)
{
	if (!subject || !subject->Owner || !newOwner || subject->Owner == newOwner)
	{
		return;
	}

	// Buildings keep the engineer semantics: repair friendly, capture enemy.
	if (BuildingClass* building = abstract_cast<BuildingClass*>(subject))
	{

		this->ApplyEngineerBuildingEffect(building, newOwner);
		return;
	}

	// Unit/infantry/aircraft: engine ownership transfer, then clear old orders
	// so the new owner does not inherit a stale attack/move command.
	subject->SetOwningHouse(newOwner, true);
	subject->SetTarget(nullptr);
	subject->SetDestination(nullptr, false);
}

void SkillStatus::ApplyOwnerTransfer(const SkillTypeData* data, const SkillStageData& stage,
	TargetClass target, CellStruct cell)
{
	if (!data || stage.OwnerTransfer == SkillOwnerTransfer::None
		|| !this->pTechno || !this->pTechno->Owner)
	{
		return;
	}



	AbstractClass* targetObject = target.As_Object();
	if (!targetObject)
	{
		if (CellClass* pCell = MapClass::Instance.TryGetCellAt(cell))
		{
			targetObject = pCell->GetContent();
		}
	}
	TechnoClass* targetTechno = abstract_cast<TechnoClass*>(targetObject);
	if (!targetTechno || !targetTechno->Owner || targetTechno == this->pTechno
		|| !this->IsValidTarget(data->Id, targetTechno))
	{

		return;
	}



	if (stage.OwnerTransfer == SkillOwnerTransfer::ToCaster)
	{
		// Caster captures the target.
		this->ApplyOwnershipTransfer(targetTechno, this->pTechno->Owner);
	}
	else if (stage.OwnerTransfer == SkillOwnerTransfer::ToTarget)
	{
		// Target's House captures the caster.
		this->ApplyOwnershipTransfer(this->pTechno, targetTechno->Owner);
	}
}

void SkillStatus::InitStageRuntime(const SkillTypeData* data, const SkillStageData& stage, SkillStageRuntime& runtime,
	TargetClass target, CellStruct cell)
{
	runtime = {};
	runtime.Timer = stage.Infinite ? -1 : std::max(1, stage.Duration);
	runtime.WeaponTimers.resize(stage.Weapons.size());
	for (size_t i = 0; i < stage.Weapons.size(); ++i)
	{
		runtime.WeaponTimers[i] = stage.Weapons[i].Interval;
		if (stage.Weapons[i].Interval <= 0)
		{
			this->ApplyWeaponEffect(data, stage.Weapons[i].Weapon, target, cell, stage.Settings);
		}
	}
	runtime.AttachTimers.resize(stage.AttachEffects.size());
	for (size_t i = 0; i < stage.AttachEffects.size(); ++i)
	{
		runtime.AttachTimers[i] = stage.AttachEffects[i].Interval;
		if (stage.AttachEffects[i].Interval <= 0)
		{
			this->ApplyAttachEffect(data, stage.AttachEffects[i].SingleEffectList, target, cell, stage.Settings);
		}
	}
	runtime.RemoveTimers.resize(stage.RemoveEffects.size());
	for (size_t i = 0; i < stage.RemoveEffects.size(); ++i)
	{
		runtime.RemoveTimers[i] = stage.RemoveEffects[i].Interval;
	}
	this->InitSpawnTimers(stage.Spawns, runtime.SpawnTimers);
}

void SkillStatus::TickStageRuntime(const SkillTypeData* data, const SkillStageData& stage,
	SkillStageRuntime& runtime, TargetClass target, CellStruct cell, bool consumeReady)
{
	for (size_t i = 0; i < stage.Weapons.size() && i < runtime.WeaponTimers.size(); ++i)
	{
		const int interval = stage.Weapons[i].Interval;
		if (interval <= 0)
		{
			continue;
		}
		if (--runtime.WeaponTimers[i] <= 0)
		{
			this->ApplyWeaponEffect(data, stage.Weapons[i].Weapon, target, cell, stage.Settings);
			runtime.WeaponTimers[i] = interval;
		}
	}
	for (size_t i = 0; i < stage.AttachEffects.size() && i < runtime.AttachTimers.size(); ++i)
	{
		const int interval = stage.AttachEffects[i].Interval;
		if (interval <= 0)
		{
			continue;
		}
		if (--runtime.AttachTimers[i] <= 0)
		{
			this->ApplyAttachEffect(data, stage.AttachEffects[i].SingleEffectList, target, cell, stage.Settings);
			runtime.AttachTimers[i] = interval;
		}
	}
	for (size_t i = 0; i < stage.RemoveEffects.size() && i < runtime.RemoveTimers.size(); ++i)
	{
		const int interval = stage.RemoveEffects[i].Interval;
		if (interval <= 0)
		{
			continue;
		}
		if (--runtime.RemoveTimers[i] <= 0)
		{
			if (!stage.RemoveEffects[i].SingleEffectList.empty() && this->pTechno)
			{
				SkillPhobosAE::DetachByName(this->pTechno, stage.RemoveEffects[i].SingleEffectList);
			}
			runtime.RemoveTimers[i] = interval;
		}
	}
	this->TickSpawnTimers(data, stage.Spawns, runtime.SpawnTimers,
		cell, consumeReady, stage.KillOccupying, stage.SpawnOnTerrains);
}

void SkillStatus::ApplyAttachEffect(const SkillTypeData* data, const std::vector<std::string>& effects,
	TargetClass target, CellStruct cell, const SkillEffectSettings& settings)
{
	if (!data || effects.empty() || !this->pTechno)
	{
		return;
	}

	const SkillEffectSettings& cfg = settings;
	AbstractClass* pTarget = this->ResolveEffectTarget(data, target, cell);
	if (!pTarget)
	{
		return;
	}

	TechnoClass* aeTarget = nullptr;
	if (cfg.AttachEffectTargetType == SkillEffectTargetType::Self)
	{
		aeTarget = this->pTechno;
	}
	else if (cfg.AttachEffectTargetType == SkillEffectTargetType::Target)
	{
		aeTarget = abstract_cast<TechnoClass*>(pTarget);
	}
	else if (data->Type == SkillType::Self)
	{
		aeTarget = this->pTechno;
	}
	else if (data->Type == SkillType::Target)
	{
		aeTarget = abstract_cast<TechnoClass*>(pTarget);
		if (!aeTarget)
		{

		}
	}

	if (aeTarget && aeTarget != this->pTechno && data->Type == SkillType::Target
		&& !this->IsManualForceFireActive()
		&& !this->IsValidTarget(data->Id, aeTarget))
	{
		return;
	}
	if (aeTarget)
	{
		SkillPhobosAE::Attach(aeTarget, effects, this->pTechno, this->pTechno->Owner);
	}
}

void SkillStatus::ApplyStageHooks(const SkillTypeData* data, const SkillStageHooks& hooks,
	bool start, TargetClass target, CellStruct cell, const SkillEffectSettings& settings)
{
	if (!data || !this->pTechno)
	{
		return;
	}

	const std::vector<WeaponTypeClass*>& weapons =
		start ? hooks.StartWeapons : hooks.EndWeapons;
	for (WeaponTypeClass* weapon : weapons)
	{
		this->ApplyWeaponEffect(data, weapon, target, cell, settings);
	}

	const std::vector<std::string>& effects =
		start ? hooks.StartAttachEffects : hooks.EndAttachEffects;
	if (!effects.empty())
	{
		this->ApplyAttachEffect(data, effects, target, cell, settings);
	}
}
void SkillStatus::ClearEngineTarget(bool guard)
{
	if (!this->pTechno)
	{
		return;
	}
	this->pTechno->SetTarget(nullptr);
	if (guard)
	{
		this->pTechno->Guard();
	}
}

void SkillStatus::ClearRecordedClickPoint()
{
	this->RecordedPoint = {};
	this->ActiveRecordedPoint = {};
}

void SkillStatus::ApplyStageTarget(const SkillTypeData* data, const SkillStageData& stage,
	uint8_t targetKind, TargetClass target, CellStruct cell)
{
	if (!data || !this->pTechno)
	{
		return;
	}
	if (targetKind == 0)
	{
		// Self/Production keep their existing attack target untouched.
		return;
	}
	int mode = stage.SetTarget;
	if (mode < 0)
	{
		mode = data->SetTarget ? 1 : 0;
	}
	if (mode != 1)
	{
		return;
	}
	AbstractClass* attackTarget = target.As_Object();
	if (!attackTarget)
	{
		attackTarget = MapClass::Instance.GetCellAt(cell);
	}
	if (attackTarget)
	{
		this->pTechno->SetTarget(attackTarget);
		this->pTechno->QueueMission(Mission::Attack, false);
	}
}

void SkillStatus::ExecuteCast(uint64_t skillId, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast)
{


	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}
	if (!this->CanCastByDesignators(skillId, cell, true))
	{
		SkillStatus::PlayFailFeedback(data);
		return;
	}
	if (data->HasBuildingEffect()
		&& (targetKind != 2
			|| !abstract_cast<BuildingClass*>(target.As_Object())))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}
	if (data->HasOwnerTransfer() && targetKind != 2)
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}
	const bool forceFire = this->IsManualForceFireActive();
	const bool kindOk =
		((data->Type == SkillType::Self || IsProductionSkill(data)) && targetKind == 0)
		|| (data->Type == SkillType::Target
			&& (targetKind == 2
				|| ((data->AllowGround || (forceFire && data->AllowGroundTarget)) && targetKind == 1)
				|| (data->UseOnSelf && targetKind == 0)));
	if (!kindOk)
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}
	if (data->Type == SkillType::Target && targetKind != 0
		&& !this->IsCellAllowed(skillId, cell))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}
	if (data->Type == SkillType::Self && this->pTechno
		&& !IsLandAllowed(data, CellClass::Coord2Cell(this->pTechno->GetCoords())))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (data->Type == SkillType::Target && targetKind == 2
		&& !forceFire
		&& !this->IsValidTarget(skillId, target.As_Object()))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (data->RecordClickPoint)
	{
		RecordedClickPoint recorded{};
		if (targetKind == 2)
		{
			if (ObjectClass* obj = abstract_cast<ObjectClass*>(target.As_Object()))
			{
				recorded.Valid = true;
				recorded.IsObject = true;
				recorded.Target = target;
			}
		}
		else if (targetKind == 1)
		{
			recorded.Valid = true;
			recorded.Cell = cell;
		}
		if (recorded.Valid)
		{
			this->RecordedPoint = recorded;
			this->ActiveRecordedPoint = {};
		}
	}

	if (data->UseRecordedPoint && this->RecordedPoint.Valid)
	{
		this->ActiveRecordedPoint = this->RecordedPoint;
		this->RecordedPoint = {};
	}

	if (!this->IsAimingReady(data, targetKind, cell, target))
	{
		if (!this->CanCast(skillId))
		{
			return;
		}

		if (this->Pending.Phase != PendingCastPhase::Aiming)
		{
			const int preserveSlot = (this->Pending.Active && this->Pending.SkillId == skillId)
				? this->Pending.Ctx.Slot : this->Ctx.Slot;
			if (this->Pending.Active)
			{
				this->CancelPendingCast(true, this->Pending.SkillId == skillId);
			}
			this->ReportUiChange(skillId, SkillUiChangeKind::PendingStart,
				0, 1, "execute-aim");
			this->Pending = {};
			this->Pending.Phase = PendingCastPhase::Aiming;
			this->Pending.SkillId = skillId;
			this->Pending.Kind = targetKind;
			this->Pending.Cell = cell;
			this->Pending.Target = target;
			this->Pending.AutoCast = autoCast;
			this->Pending.Ctx = { this->Ctx.Channel, preserveSlot, forceFire };
			if (!autoCast)
			{
				this->pTechno->Guard();
			}
		}
		this->UpdateAim(data, targetKind, cell, target);
		return;
	}

	if (!this->CanCast(skillId))
	{
		return;
	}

	if (this->Pending.Active && this->Pending.SkillId != skillId)
	{
		this->CancelPendingCast();
	}
	if (!this->Pending.Active)
	{
		this->ReadyTicket.Consumed = false;
	}
	const bool announcePending = !this->Pending.Active;

	if (data->Windup.Duration > 0)
	{
		this->ApplyTeleport(data, data->Windup, cell);
		this->BeginStage(PendingCastPhase::Windup, data, data->Windup, this->Pending.Windup,
			targetKind, cell, target, autoCast, false);

		if (FootClass* foot = abstract_cast<FootClass*>(this->pTechno))
		{
			foot->StopMoving();
		}
		if (!autoCast)
		{
			this->pTechno->Guard();
		}
		this->StartStageAnim(data->Windup, true);
		if (announcePending)
		{
			this->ReportUiChange(skillId, SkillUiChangeKind::PendingStart,
				0, 1, "execute-cast");
		}
		return;
	}

	if (!this->CanSpawnAt(data, cell))
	{
		if (!this->Pending.Active)
		{
			this->ReadyTicket.Reset();
		}
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (this->IsReadyNextBlocked(data->Id))
	{
		if (!this->Pending.Active)
		{
			this->ReadyTicket.Reset();
		}
		SkillStatus::PlayFailFeedback(data);
		return;
	}


	if (!this->Pay(data))
	{
		if (!this->Pending.Active)
		{
			this->ReadyTicket.Reset();
		}
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (announcePending)
	{
		this->ReportUiChange(skillId, SkillUiChangeKind::PendingStart,
			0, 1, "execute-cast");
	}
	++this->CastAdmissionSerial;
	this->StartChannel(data, targetKind, cell, target, autoCast);
	if (!this->Pending.Active)
	{
		this->ReadyTicket.Reset();
		if (announcePending)
		{
			this->ReportUiChange(skillId, SkillUiChangeKind::PendingEnd,
				1, 0, "execute-cast-end");
		}
	}
}

void SkillStatus::RequestCast(uint64_t skillId, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast)
{


	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	const bool canCast = data && this->pTechno && this->CanCast(skillId);
	if (data && data->CostHealth > 0)
	{

	}
	if (!data || !this->pTechno || !canCast)
	{
		return;
	}
	if (this->IsReadyNextBlocked(data->Id))
	{
		SkillStatus::PlayFailFeedback(data);
		return;
	}
	if (!this->CanCastByDesignators(skillId, cell, true))
	{
		SkillStatus::PlayFailFeedback(data);
		return;
	}

	if (data->HasBuildingEffect()
		&& (targetKind != 2
			|| !abstract_cast<BuildingClass*>(target.As_Object())))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}
	if (data->HasOwnerTransfer() && targetKind != 2)
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (!autoCast && this->Pending.Active && this->Pending.AutoCast)
	{
		this->CancelPendingCast();
	}

	const bool kindOk =
		((data->Type == SkillType::Self || IsProductionSkill(data)) && targetKind == 0)
		|| (data->Type == SkillType::Target
			&& (targetKind == 2
				|| (data->AllowGround && targetKind == 1)
				|| (data->UseOnSelf && targetKind == 0)));
	if (!kindOk)
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (data->Type == SkillType::Target && targetKind == 2 && !this->IsValidTarget(skillId, target.As_Object()))
	{
		SkillStatus::PlayFailFeedback(SkillTypeRegistry::Get(skillId));
		return;
	}

	if (data->Type == SkillType::Self)
	{
		this->ExecuteCast(skillId, targetKind, cell, target, autoCast);
		return;
	}

	if (data->Range > 0 && !this->IsInRangeForSkill(data, cell, data->Range, data->MinRange))
	{
		if (data->UseRecordedPointForRange
			|| !abstract_cast<FootClass*>(this->pTechno))
		{
			SkillStatus::PlayFailFeedback(data);

			return;
		}
		if (this->Pending.Active)
		{
			this->CancelPendingCast();
		}
		this->ReportUiChange(skillId, SkillUiChangeKind::PendingStart,
			0, 1, "request-approach");
		this->Pending = {};
		this->Pending.SkillId = skillId;
		this->Pending.Kind = targetKind;
		this->Pending.Cell = cell;
		this->Pending.Target = target;
		this->Pending.AutoCast = autoCast;
		this->Pending.Ctx = { this->Ctx.Channel, this->Ctx.Slot, this->IsManualForceFireActive() };

		this->Pending.Phase = SkillLogic::SelectOutOfRangeApproachPhase(
			this->IsTooCloseForSkill(data, cell, data->MinRange),
			data->ApproachTarget, targetKind);
		if (this->Pending.Phase == PendingCastPhase::Retreating)
		{
			this->MoveAwayFromTarget(cell, data->MinRange + 1);
			return;
		}
		if (this->Pending.Phase == PendingCastPhase::EngineApproach)
		{
			AbstractClass* approachTarget = target.As_Object();
			if (!approachTarget || !this->StartEngineApproach(approachTarget))
			{
				this->CancelPendingCast();
			}
			return;
		}

		AbstractClass* moveDest = nullptr;
		if (targetKind == 2)
		{
			moveDest = target.As_Object();
		}
		if (!moveDest)
		{
			moveDest = MapClass::Instance.TryGetCellAt(cell);
		}
		if (!this->IssueSimMoveTo(moveDest))
		{
			this->CancelPendingCast();
		}
		return;
	}

	this->ExecuteCast(skillId, targetKind, cell, target, autoCast);
}

void SkillStatus::SetAutoCastEnabled(uint64_t skillId, bool enabled)
{
	SkillRuntime* runtime = this->GetRuntime(skillId);
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	const bool aiAutoCast = data && data->AutoCastForAI
		&& this->pTechno && this->pTechno->Owner
		&& !this->pTechno->Owner->IsControlledByHuman();
	if (!runtime || !data || (!data->AutoCast && !aiAutoCast))
	{
		return;
	}

	if (runtime->AutoCastEnabled != enabled)
	{
		this->ReportUiChange(skillId, SkillUiChangeKind::AutoCastToggle,
			runtime->AutoCastEnabled ? 1 : 0, enabled ? 1 : 0, "autocast");
		if (enabled)
		{
			++this->AutoCastEnabledCount;
		}
		else if (this->AutoCastEnabledCount > 0)
		{
			--this->AutoCastEnabledCount;
		}
	}
	runtime->AutoCastEnabled = enabled;
	runtime->AutoCastTimer = 0;
	if (!enabled && this->Pending.Active && this->Pending.AutoCast)
	{
		this->CancelPendingCast();
	}
}
bool SkillStatus::IsValidTarget(uint64_t skillId, AbstractClass* target)
{
	return this->IsValidTargetWithMarks(skillId, target, nullptr);
}

bool SkillStatus::IsValidTargetWithMarks(uint64_t skillId, AbstractClass* target,
	const std::vector<std::string>* cachedMarks)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	TechnoClass* techno = abstract_cast<TechnoClass*>(target);
	if (!data || data->Type != SkillType::Target || !techno)
	{
		return false;
	}

	if (!techno->IsAlive || techno->InLimbo)
	{
		return false;
	}
	if (!this->IsCellAllowed(skillId, CellClass::Coord2Cell(techno->GetCoords())))
	{
		return false;
	}

	if (data->HasBuildingEffect())
	{
		// BuildingEffect is architecture-level: only BuildingClass is legal.
		// Ownership is still controlled by the normal Affects* switches.
		BuildingClass* building = abstract_cast<BuildingClass*>(target);
		if (!building || !building->Owner || !this->pTechno || !this->pTechno->Owner)
		{
			return false;
		}
		if (!data->TargetFilter.CanAffectHouse(
			this->pTechno->Owner, building->Owner)
			|| !data->TargetFilter.CanAffectType(building))
		{
			return false;
		}
		if (data->TargetFilter.HasMarks())
		{
			if (cachedMarks)
			{
				if (!data->TargetFilter.OnMark(*cachedMarks))
				{
					return false;
				}
			}
			else
			{
				std::vector<std::string> marks{};
				SkillPhobosAE::GetMarks(building, marks);
				if (!data->TargetFilter.OnMark(marks))
				{
					return false;
				}
			}
		}
		return true;
	}

	const bool airborne = techno->IsInAir();
	if ((airborne && !data->AllowAir) || (!airborne && !data->AllowGroundTarget))
	{
		return false;
	}

	if (!data->TargetFilter.CanAffectHouse(this->pTechno->Owner, techno->Owner)
		|| !data->TargetFilter.CanAffectType(techno))
	{
		return false;
	}

	const Armor armor = techno->GetTechnoType()->Armor;
	const int armorIndex = static_cast<int>(armor);
	if (armorIndex >= 0 && armorIndex < 11)
	{
		if (data->Versus[armorIndex] == 0)
		{
			return false;
		}
	}
	else
	{
		const std::string armorName = SkillIni::ResolveCustomArmorName(armorIndex);
		auto it = data->VersusCustom.find(armorName);
		if (it != data->VersusCustom.end() && it->second == 0)
		{
			return false;
		}
	}

	if (data->TargetFilter.HasMarks())
	{
		if (cachedMarks)
		{
			if (!data->TargetFilter.OnMark(*cachedMarks))
			{
				return false;
			}
		}
		else
		{
			std::vector<std::string> marks{};
			SkillPhobosAE::GetMarks(techno, marks);
			if (!data->TargetFilter.OnMark(marks))
			{
				return false;
			}
		}
	}

	return true;
}
bool SkillStatus::IsLandAllowed(const SkillTypeData* data, const CellStruct& cell)
{
	if (!data || data->NotAffectLands.empty())
	{
		return true;
	}
	CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
	if (!pCell)
	{
		return false;
	}
	LandType land = pCell->LandType;
	if (land == LandType::Water && (pCell->Flags & CellFlags::Bridge))
	{
		land = LandType::Road;
	}
	return !data->IsLandBlocked(land);
}

bool SkillStatus::IsCellAllowed(uint64_t skillId, const CellStruct& cell)
{
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !this->pTechno || !this->pTechno->Owner)
	{
		return false;
	}
	if (!IsLandAllowed(data, cell))
	{
		return false;
	}
	if (!data->SubjectToCliffs && !data->SubjectToWalls)
	{
		return true;
	}
	CellClass* target = MapClass::Instance.TryGetCellAt(cell);
	CellClass* source = MapClass::Instance.TryGetCellAt(this->pTechno->GetCoords());
	if (!source || !target)
	{
		return false;
	}
	const CellStruct start = CellClass::Coord2Cell(this->pTechno->GetCoords());
	int x0 = static_cast<int>(start.X);
	int y0 = static_cast<int>(start.Y);
	const int x1 = static_cast<int>(cell.X);
	const int y1 = static_cast<int>(cell.Y);
	const int dx = std::abs(x1 - x0);
	const int sx = x0 < x1 ? 1 : -1;
	const int dy = -std::abs(y1 - y0);
	const int sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	CellClass* previous = source;
	while (x0 != x1 || y0 != y1)
	{
		const int e2 = 2 * err;
		if (e2 >= dy)
		{
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx)
		{
			err += dx;
			y0 += sy;
		}
		CellClass* current = MapClass::Instance.TryGetCellAt(
			CellStruct{ static_cast<short>(x0), static_cast<short>(y0) });
		if (!current)
		{
			continue;
		}
		if (data->SubjectToCliffs && previous
			&& current != source
			&& TrajectoryHelper::IsCliffHit(source, previous, current))
		{
			return false;
		}
		if (data->SubjectToWalls
			&& TrajectoryHelper::IsWallHit(source, current, target, this->pTechno->Owner))
		{
			return false;
		}
		previous = current;
	}
	return true;
}

bool SkillStatus::ForceCast(uint64_t skillId, uint8_t targetKind,
	CellStruct cell, TargetClass target)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !this->pTechno || !this->pTechno->IsAlive || this->pTechno->InLimbo)
	{
		return false;
	}
	if (!this->CanCastByDesignators(skillId, cell, true))
	{
		return false;
	}
	if (IsProductionSkill(data))
	{
		return false;
	}
	const bool kindOk =
		((data->Type == SkillType::Self || IsProductionSkill(data)) && targetKind == 0)
		|| (data->Type == SkillType::Target
			&& (targetKind == 2
				|| (data->AllowGround && targetKind == 1)
				|| (data->UseOnSelf && targetKind == 0)));
	if (!kindOk)
	{
		return false;
	}
	if (data->HasBuildingEffect()
		&& (targetKind != 2 || !abstract_cast<BuildingClass*>(target.As_Object())))
	{
		return false;
	}
	if (data->HasOwnerTransfer() && targetKind != 2)
	{
		return false;
	}
	if (data->Type == SkillType::Target && targetKind == 2
		&& !this->IsValidTarget(skillId, target.As_Object()))
	{
		return false;
	}
	if (data->Type == SkillType::Target && targetKind != 0
		&& !this->IsCellAllowed(skillId, cell))
	{
		return false;
	}
	if (data->Type == SkillType::Self
		&& !IsLandAllowed(data, CellClass::Coord2Cell(this->pTechno->GetCoords())))
	{
		return false;
	}

	// Forced cast: no cost, cooldown, charge, range, aiming or UI event.
	// It reuses the skill's stage effects and target validation only.
	this->ApplyTeleport(data, data->Cast, cell);
	this->ApplyStageHooks(data, data->Cast.Hooks, true, target, cell, data->Cast.Settings);
	for (const SkillChannelWeaponData& weapon : data->Cast.Weapons)
	{
		this->ApplyWeaponEffect(data, weapon.Weapon, target, cell, data->Cast.Settings);
	}
	for (const SkillChannelAttachData& effect : data->Cast.AttachEffects)
	{
		this->ApplyAttachEffect(data, effect.SingleEffectList, target, cell, data->Cast.Settings);
	}
	this->FinishStage(data, data->Cast, cell, target, false, true);
	return true;
}

bool SkillStatus::ForceCastAttackTarget(uint64_t sourceSkillId)
{
	if (!this->pTechno || !this->pTechno->IsAlive || this->pTechno->InLimbo
		|| sourceSkillId == 0)
	{
		return false;
	}
	SkillTypeData* data = SkillTypeRegistry::Get(sourceSkillId);
	if (!data || data->Type != SkillType::Target)
	{
		return false;
	}
	AbstractClass* attackTarget = this->pTechno->Target;
	if (!attackTarget)
	{
		return false;
	}
	if (data->HasBuildingEffect()
		&& !abstract_cast<BuildingClass*>(attackTarget))
	{
		return false;
	}
	if (!this->IsValidTarget(sourceSkillId, attackTarget))
	{
		return false;
	}
	const CellStruct cell = CellClass::Coord2Cell(attackTarget->GetCoords());
	if (!this->IsCellAllowed(sourceSkillId, cell))
	{
		return false;
	}
	TargetClass target(attackTarget);
	// External skill: no ownership/pending check. Build a fresh pending and
	// aim it at the engine attack target of the AE victim.
	this->Pending = {};
	this->Pending.SkillId = sourceSkillId;
	this->Pending.Kind = 2;
	this->Pending.Cell = cell;
	this->Pending.Target = target;
	this->Pending.AutoCast = true;
	this->StartCast(data, 2, cell, target, true);
	if (this->Pending.Cast.Timer <= 0)
	{
		this->Pending = {};
	}
	return true;
}
bool SkillStatus::IsAutoCastEnabled(uint64_t skillId)
{
	SkillRuntime* runtime = this->GetRuntime(skillId);
	return runtime && runtime->AutoCastEnabled;
}

bool SkillStatus::HasPendingCast() const
{
	return this->Pending.IsActive();
}

void SkillStatus::CancelPendingCast(bool report, bool keepReadyContext)
{
	this->StopActionAnim();
	const uint64_t pendingSkill = this->Pending.SkillId;
	const bool pendingActive = this->Pending.IsActive();
	this->Pending = {};
	if (!keepReadyContext)
	{
		this->ReadyTicket.Reset();
		for (auto& [skillId, prod] : this->Productions)
		{
			prod.PendingPlace = false;
			prod.PendingPlaceCell = {};
		}
	}
	this->ClearInfantryFacingLock();
	if (report && pendingActive && pendingSkill != 0)
	{
		this->ReportUiChange(pendingSkill, SkillUiChangeKind::PendingEnd,
			1, 0, "cancel-pending");
	}
}

bool SkillStatus::IsChanneling(uint64_t skillId) const
{
	return SkillLogic::IsChannelingPhase(
		this->Pending.Phase, this->Pending.SkillId, skillId);
}

bool SkillStatus::KillChanneling(const SkillChannelingFilter& filter)
{
	if (!this->IsChanneling(this->Pending.SkillId))
	{
		return false;
	}
	if (filter.KillAll)
	{

		this->CancelPendingCast();
		return true;
	}
	SkillTypeData* data = SkillTypeRegistry::Get(this->Pending.SkillId);
	if (!data)
	{
		return false;
	}

	auto typeMatches = [&](const std::string& name)
	{
		return uppercase(name) == uppercase(data->ID) || uppercase(name) == uppercase(data->Name);
	};
	bool typeOk = filter.AffectTypes.empty();
	for (const std::string& name : filter.AffectTypes)
	{
		if (typeMatches(name)) { typeOk = true; break; }
	}
	for (const std::string& name : filter.NotAffectTypes)
	{
		if (typeMatches(name)) { typeOk = false; break; }
	}
	if (!typeOk)
	{
		return false;
	}

	auto hasMark = [&](const std::string& mark)
	{
		for (const std::string& skillMark : data->Marks)
		{
			if (uppercase(mark) == uppercase(skillMark)) return true;
		}
		return false;
	};
	bool markOk = filter.AffectMarks.empty();
	for (const std::string& mark : filter.AffectMarks)
	{
		if (hasMark(mark)) { markOk = true; break; }
	}
	for (const std::string& mark : filter.NotAffectMarks)
	{
		if (hasMark(mark)) { markOk = false; break; }
	}
	if (!markOk)
	{
		return false;
	}


	this->CancelPendingCast();
	return true;
}

void SkillStatus::OnNewOrder()
{
	this->InvalidateWorkCache();
	if (this->Pending.Active && !this->Pending.IssuingCommand)
	{
		this->CancelPendingCast();
	}
	for (auto& [skillId, prod] : this->Productions)
	{
		if (prod.PendingPlace)
		{
			prod.PendingPlace = false;
			prod.PendingPlaceCell = {};
		}
	}
}

void SkillStatus::OnStopOrder()
{
	this->OnNewOrder();

	for (auto& [skillId, runtime] : this->Runtimes)
	{
		const SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		const int pauseFrames = std::max(15, data ? data->AutoCastInterval : 15);
		runtime.AutoCastTimer = std::max(runtime.AutoCastTimer, pauseFrames);
		for (SkillRuntimeChannel& ch : runtime.ExtraChannels)
		{
			ch.AutoCastTimer = std::max(ch.AutoCastTimer, pauseFrames);
		}
	}

	if (BuildingClass* bld = abstract_cast<BuildingClass*>(this->pTechno))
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

void SkillStatus::OnOwnerChanged(HouseClass* oldOwner, HouseClass* newOwner)
{
	(void)oldOwner;
	this->InvalidateWorkCache();
	if (this->Pending.Active)
	{
		this->CancelPendingCast(true, false);
	}
	this->ReadyTicket.Reset();
	this->ClearRecordedClickPoint();
	this->CastQueue.clear();
	this->CastQueueCursors.clear();

	if (!this->Productions.empty() || !this->ProductionQueues.empty())
	{
		for (const auto& [skillId, prod] : this->Productions)
		{
			(void)prod;
			this->StopFactoryProduction(skillId);
		}
		this->Productions.clear();
		this->ProductionQueues.clear();
	}

	const bool humanControlled = newOwner && newOwner->IsControlledByHuman();
	this->AutoCastEnabledCount = 0;
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		const SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (data && data->AutoCastForAI && !data->AutoCast)
		{
			runtime.AutoCastEnabled = !humanControlled;
			runtime.AutoCastTimer = 0;
		}
		if (runtime.AutoCastEnabled)
		{
			++this->AutoCastEnabledCount;
		}
	}

	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	this->RefreshComponentActivity();
}

void SkillStatus::LockChannel()
{
	if (!this->pTechno || !this->IsChanneling(this->Pending.SkillId))
	{
		return;
	}

	if (FootClass* foot = abstract_cast<FootClass*>(this->pTechno))
	{
		if (foot->Destination || (foot->Locomotor && foot->Locomotor->Is_Moving()))
		{
			foot->StopMoving();
		}
	}

	if (this->pTechno->CurrentMission != Mission::Guard)
	{
		this->Pending.IssuingCommand = true;
		this->pTechno->Guard();
		this->Pending.IssuingCommand = false;
	}
	if (this->pTechno->Target)
	{
		this->pTechno->SetTarget(nullptr);
	}

	CoordStruct targetPos = CellClass::Cell2Coord(this->Pending.Cell);
	if (ObjectClass* obj = this->Pending.Target.As_Object())
	{
		targetPos = obj->GetCoords();
	}
	const DirStruct desired = this->InfantryFacingLocked
		? DirStruct(this->InfantryLockedFacingRaw)
		: Point2Dir(this->pTechno->GetCoords(), targetPos);
	this->pTechno->PrimaryFacing.SetCurrent(desired);
}

bool SkillStatus::ResolveRecordedPointCoords(CoordStruct& out) const
{
	const RecordedClickPoint* point = nullptr;
	if (this->RecordedPoint.Valid)
	{
		point = &this->RecordedPoint;
	}
	else if (this->ActiveRecordedPoint.Valid)
	{
		point = &this->ActiveRecordedPoint;
	}
	if (!point)
	{
		return false;
	}
	if (point->IsObject)
	{
		TargetClass recordedTarget = point->Target;
		ObjectClass* object = abstract_cast<ObjectClass*>(recordedTarget.As_Object());
		if (!object || !object->IsAlive || object->InLimbo)
		{
			return false;
		}
		out = object->GetCoords();
		return true;
	}
	CellClass* cell = MapClass::Instance.TryGetCellAt(point->Cell);
	if (!cell)
	{
		return false;
	}
	out = cell->GetCoordsWithBridge();
	return true;
}

bool SkillStatus::IsInRangeFrom(const CellStruct& targetCell, int range, int minRange,
	const CoordStruct& origin)
{
	if (range <= 0)
	{
		return true;
	}
	const CoordStruct targetPos = CellClass::Cell2Coord(targetCell);
	const long long dx = static_cast<long long>(targetPos.X) - origin.X;
	const long long dy = static_cast<long long>(targetPos.Y) - origin.Y;
	const long long distanceSq = dx * dx + dy * dy;
	const long long minDistance = static_cast<long long>(minRange) * 256;
	const long long maxDistance = static_cast<long long>(range) * 256;
	if (minRange > 0 && distanceSq < minDistance * minDistance)
	{
		return false;
	}
	return distanceSq <= maxDistance * maxDistance;
}

bool SkillStatus::IsTooCloseFrom(const CellStruct& targetCell, int minRange,
	const CoordStruct& origin)
{
	if (minRange <= 0)
	{
		return false;
	}
	const CoordStruct targetPos = CellClass::Cell2Coord(targetCell);
	const long long dx = static_cast<long long>(targetPos.X) - origin.X;
	const long long dy = static_cast<long long>(targetPos.Y) - origin.Y;
	const long long minDistance = static_cast<long long>(minRange) * 256;
	return dx * dx + dy * dy < minDistance * minDistance;
}

bool SkillStatus::IsInRange(const CellStruct& targetCell, int range, int minRange)
{
	return this->pTechno
		&& this->IsInRangeFrom(targetCell, range, minRange, this->pTechno->GetCoords());
}

bool SkillStatus::IsTooClose(const CellStruct& targetCell, int minRange)
{
	return this->pTechno
		&& this->IsTooCloseFrom(targetCell, minRange, this->pTechno->GetCoords());
}

bool SkillStatus::GetRecordedPointCoords(CoordStruct& out) const
{
	return this->ResolveRecordedPointCoords(out);
}

bool SkillStatus::IsInRangeForSkill(const SkillTypeData* data, const CellStruct& targetCell,
	int range, int minRange)
{
	if (!this->pTechno)
	{
		return false;
	}
	CoordStruct origin = this->pTechno->GetCoords();
	if (data && data->UseRecordedPointForRange)
	{
		this->ResolveRecordedPointCoords(origin);
	}
	return this->IsInRangeFrom(targetCell, range, minRange, origin);
}

bool SkillStatus::IsTooCloseForSkill(const SkillTypeData* data, const CellStruct& targetCell,
	int minRange)
{
	if (!this->pTechno)
	{
		return false;
	}
	CoordStruct origin = this->pTechno->GetCoords();
	if (data && data->UseRecordedPointForRange)
	{
		this->ResolveRecordedPointCoords(origin);
	}
	return this->IsTooCloseFrom(targetCell, minRange, origin);
}

bool SkillStatus::IssueSimMoveTo(AbstractClass* destination)
{
	if (!this->pTechno || !destination)
	{
		return false;
	}
	FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
	if (!foot)
	{
		return false;
	}
	this->Pending.IssuingCommand = true;
	SetTechnoFocus(this->pTechno, nullptr);
	foot->ClearNavigationList();
	this->pTechno->SetTarget(nullptr);
	this->pTechno->SetDestination(destination, true);
	this->pTechno->QueueMission(Mission::Move, false);
	this->Pending.IssuingCommand = false;
	return true;
}

void SkillStatus::MoveToRange(const CellStruct& targetCell, int range)
{
	(void)range;
	if (!this->pTechno)
	{
		return;
	}

	if (CellClass* pTargetCell = MapClass::Instance.TryGetCellAt(targetCell))
	{
		this->IssueSimMoveTo(pTargetCell);
	}
}
bool SkillStatus::IsAimingReady(const SkillTypeData* data, uint8_t targetKind, const CellStruct& cell, TargetClass target)
{
	if (!data || data->GetAimSettings().Weapon.OmniFire || data->Type == SkillType::Self || !this->pTechno)
	{
		return true;
	}
	if (this->pTechno->WhatAmI() == AbstractType::Building && !this->pTechno->HasTurret())
	{
		return true;
	}

	CoordStruct targetPos{};
	if (targetKind == 2)
	{
		ObjectClass* object = target.As_Object();
		if (!object)
		{
			return false;
		}
		targetPos = object->GetCoords();
	}
	else
	{
		targetPos = CellClass::Cell2Coord(cell);
	}

	const CoordStruct myPos = this->pTechno->GetCoords();
	if (targetPos.X == myPos.X && targetPos.Y == myPos.Y && targetPos.Z == myPos.Z)
	{
		return true;
	}

	FacingClass* facing = this->pTechno->HasTurret()
		? &this->pTechno->SecondaryFacing : &this->pTechno->PrimaryFacing;
	const DirStruct desired = Point2Dir(myPos, targetPos);
	return !facing->IsRotating() && IsFacingAligned(facing->Current(), desired);
}

void SkillStatus::UpdateAim(const SkillTypeData* data, uint8_t targetKind, const CellStruct& cell, TargetClass target)
{
	if (!data || data->GetAimSettings().Weapon.OmniFire || data->Type == SkillType::Self || !this->pTechno)
	{
		return;
	}

	CoordStruct targetPos{};
	if (targetKind == 2)
	{
		ObjectClass* object = target.As_Object();
		if (!object)
		{
			return;
		}
		targetPos = object->GetCoords();
	}
	else
	{
		targetPos = CellClass::Cell2Coord(cell);
	}

	const CoordStruct myPos = this->pTechno->GetCoords();
	if (targetPos.X == myPos.X && targetPos.Y == myPos.Y && targetPos.Z == myPos.Z)
	{
		return;
	}

	const DirStruct desired = Point2Dir(myPos, targetPos);
	if (this->pTechno->HasTurret())
	{
		this->pTechno->SecondaryFacing.SetDesired(desired);
	}
	else
	{
		this->pTechno->PrimaryFacing.SetDesired(desired);
	}
}
void SkillStatus::StartActionAnim(const SkillActionAnimData& action, bool shpOnly)
{
	if (!this->pTechno)
	{
		return;
	}

	if (shpOnly)
	{
		if (action.StartFrame <= 0 || action.FramesPerFacing <= 0)
		{
			return;
		}
		this->ActionSHP = true;
		this->ActionActive = true;
		g_ActiveActionStatus[this->pTechno] = this;
		this->RefreshComponentActivity();
		this->ActionLoop = action.Loop;
		this->ActionElapsed = 0;
		this->ActionStartFrame = action.StartFrame;
		this->ActionFramesPerFacing = action.FramesPerFacing;
		this->ActionFacings = action.Facings;
		this->ActionFrameRate = std::max(1, action.FrameRate);
	}
	else
	{
		if (InfantryClass* infantry = abstract_cast<InfantryClass*>(this->pTechno))
		{
			int startFrame = action.SeqStartFrame;
			int countFrames = action.SeqCountFrames;
			int facingMultiplier = action.SeqFacingMultiplier;

			if (countFrames <= 0)
			{
				return;
			}

			this->ActionSHP = false;
			this->ActionActive = true;
			g_ActiveActionStatus[this->pTechno] = this;
			this->RefreshComponentActivity();
			this->ActionOneShot = false;
			this->ActionLoop = action.Loop;
			this->ActionStartFrame = startFrame;
			this->ActionCountFrames = countFrames;
			this->ActionFacingMultiplier = facingMultiplier;
			this->ActionElapsed = 0;
			this->ActionFrameRate = std::max(1, action.FrameRate);
			this->ActionLoopInterval = action.LoopInterval > 0
				? action.LoopInterval
				: countFrames * this->ActionFrameRate;
			this->ActionLoopTimer = this->ActionLoopInterval;
		}
	}
}

void SkillStatus::ApplyTeleport(const SkillTypeData* data, const SkillStageData& stage, CellStruct cell)
{

	if (!data || !this->pTechno || !stage.TeleportEnabled
		|| stage.TeleportDistance < -1)
	{
		return;
	}
	const CellStruct from = CellClass::Coord2Cell(this->pTechno->GetCoords());
	CellStruct dest = cell;
	if (stage.TeleportDistance >= 0)
	{
		const long long dx = static_cast<long long>(cell.X) - from.X;
		const long long dy = static_cast<long long>(cell.Y) - from.Y;
		const long long distanceSq = dx * dx + dy * dy;
		const long long limit = stage.TeleportDistance;
		if (limit == 0)
		{
			dest = from;
		}
		else if (distanceSq > limit * limit)
		{
			const uint64_t length = IntegerSqrt(static_cast<uint64_t>(distanceSq));
			if (length == 0)
			{
				dest = from;
			}
			else
			{
				auto scaleComponent = [&](long long value) -> long long
				{
					const long long numerator = value * limit;
					const uint64_t absolute = static_cast<uint64_t>(
						numerator < 0 ? -numerator : numerator);
					const uint64_t rounded = (absolute + length / 2) / length;
					return numerator < 0
						? -static_cast<long long>(rounded)
						: static_cast<long long>(rounded);
				};
				dest.X = static_cast<short>(from.X + scaleComponent(dx));
				dest.Y = static_cast<short>(from.Y + scaleComponent(dy));
			}
		}
	}
	if (dest.X == from.X && dest.Y == from.Y)
	{
		return;
	}

	if (BuildingClass* building = abstract_cast<BuildingClass*>(this->pTechno))
	{
		const CoordStruct origin = building->GetCoords();
		building->BecomeUntargetable();
		building->BeingWarpedOut = true;
		if (building->Owner)
		{
			building->Owner->RecheckTechTree = true;
			building->Owner->RecheckPower = true;
		}
		building->DisableTemporal();
		building->Mark(MarkType::Change);
		building->Limbo();
		building->ActuallyPlacedOnMap = false;

		bool success = false;
		CellStruct landing = dest;
		for (size_t radius = 0; radius <= 12 && !success; ++radius)
		{
			for (CellSpreadEnumerator it(radius); it; ++it)
			{
				CellStruct candidate = dest;
				candidate.X = static_cast<short>(dest.X + (*it).X);
				candidate.Y = static_cast<short>(dest.Y + (*it).Y);
				if (!building->Type->CanCreateHere(candidate, building->Owner))
				{
					continue;
				}
				CellClass* pCell = MapClass::Instance.TryGetCellAt(candidate);
				if (!pCell)
				{
					continue;
				}
				++Unsorted::ScenarioInit;
				success = building->Unlimbo(pCell->GetCoordsWithBridge(), DirType::North);
				--Unsorted::ScenarioInit;
				if (success)
				{
					building->Place(false);
					landing = candidate;
					break;
				}
			}
		}

		if (!success)
		{
			++Unsorted::ScenarioInit;
			building->Unlimbo(origin, DirType::North);
			building->Place(false);
			--Unsorted::ScenarioInit;
			landing = from;

		}

		building->InLimbo = false;
		building->IsOnMap = true;
		building->ActuallyPlacedOnMap = true;
		building->NeedsRedraw = true;
		building->MarkForRedraw();
		building->BeingWarpedOut = false;
		building->EnableTemporal();
		building->Mark(MarkType::Change);
		if (building->Owner)
		{
			building->Owner->RecheckPower = true;
			building->Owner->RecheckTechTree = true;
		}

		return;
	}

	TechnoTypeClass* type = this->pTechno->GetTechnoType();
	const bool isJumpJet = type
		&& type->Locomotor == LocomotionClass::CLSIDs::Jumpjet;
	const bool keepHeight = isJumpJet || this->pTechno->IsInAir();

	CoordStruct landingPos{};
	if (!TryGetLandingPoint(this->pTechno, CellClass::Cell2Coord(dest),
		landingPos, false, true, nullptr, !keepHeight))
	{

		return;
	}

	const CoordStruct sourcePos = this->pTechno->GetCoords();
	if (keepHeight)
	{
		int height = this->pTechno->GetHeight();
		if (CellClass* sourceCell = MapClass::Instance.TryGetCellAt(sourcePos))
		{
			if (sourceCell->ContainsBridge())
			{
				height -= sourceCell->BridgeHeight;
			}
		}
		landingPos.Z += height;
	}

	this->pTechno->UnmarkAllOccupationBits(sourcePos);
	if (FootClass* foot = abstract_cast<FootClass*>(this->pTechno))
	{
		ForceStopMoving(foot);
	}
	this->pTechno->SetDestination(nullptr, true);
	if (!this->pTechno->InLimbo)
	{
		this->pTechno->Limbo();
	}
	if (!TryPutTechno(this->pTechno, landingPos, nullptr, false, true,
		false, true, nullptr, nullptr, nullptr, keepHeight, 0))
	{

		TryPutTechno(this->pTechno, sourcePos, nullptr, false, true,
			false, true, nullptr, nullptr, nullptr, keepHeight, 0);
	}
	else
	{
		const DirStruct travelDir = Point2Dir(sourcePos, landingPos);
		this->pTechno->PrimaryFacing.SetCurrent(travelDir);
		if (this->pTechno->HasTurret())
		{
			this->pTechno->SecondaryFacing.SetCurrent(travelDir);
		}
	}

}

void SkillStatus::LockInfantryFacing(uint8_t targetKind, TargetClass target, CellStruct cell)
{
	InfantryClass* infantry = abstract_cast<InfantryClass*>(this->pTechno);
	if (!infantry)
	{
		return;
	}
	DirStruct desired = infantry->PrimaryFacing.Current();
	if (targetKind != 0)
	{
		CoordStruct targetPos = CellClass::Cell2Coord(cell);
		if (ObjectClass* object = target.As_Object())
		{
			targetPos = object->GetCoords();
		}
		desired = Point2Dir(infantry->GetCoords(), targetPos);
	}
	infantry->PrimaryFacing.SetCurrent(desired);
	this->InfantryLockedFacingRaw = desired.Raw;
	this->InfantryFacingLocked = true;
}

void SkillStatus::HoldInfantryFacing()
{
	if (!this->InfantryFacingLocked)
	{
		return;
	}
	if (InfantryClass* infantry = abstract_cast<InfantryClass*>(this->pTechno))
	{
		infantry->PrimaryFacing.SetCurrent(
			DirStruct(this->InfantryLockedFacingRaw));
	}
}

void SkillStatus::ClearInfantryFacingLock()
{
	this->InfantryFacingLocked = false;
	this->InfantryLockedFacingRaw = 0;
}

void SkillStatus::BeginStage(PendingCastPhase phase, const SkillTypeData* data, const SkillStageData& stage,
	SkillStageRuntime& runtime, uint8_t targetKind, CellStruct cell,
	TargetClass target, bool autoCast, bool hooksBeforePending)
{
	if (!data || !this->pTechno)
	{
		return;
	}
	this->LockInfantryFacing(targetKind, target, cell);
	this->ApplyStageTarget(data, stage, targetKind, target, cell);
	this->ApplyCommandLink(data, stage, targetKind, cell, target);
	if (this->Pending.Active && this->Pending.SkillId != data->Id)
	{
		this->ReadyTicket.Reset();
	}
	const SkillCastContext preservedCtx{
		this->Ctx.Channel,
		(this->Pending.Active && this->Pending.SkillId == data->Id)
			? this->Pending.Ctx.Slot : this->Ctx.Slot,
		this->IsManualForceFireActive() };
	if (hooksBeforePending)
	{
		this->ApplyStageHooks(data, stage.Hooks, true, target, cell, stage.Settings);
	}
	this->Pending = {};
	this->Pending.Phase = phase;
	this->Pending.SkillId = data->Id;
	this->Pending.Kind = targetKind;
	this->Pending.Cell = cell;
	this->Pending.Target = target;
	this->Pending.AutoCast = autoCast;
	this->Pending.Ctx = preservedCtx;
	if (!hooksBeforePending)
	{
		this->ApplyStageHooks(data, stage.Hooks, true, target, cell, stage.Settings);
	}
	this->InitStageRuntime(data, stage, runtime, target, cell);
}

void SkillStatus::StartStageAnim(const SkillStageData& stage, bool force)
{
	const bool hasAnim = !stage.Anim.Seq.empty() || stage.Anim.StartFrame > 0;
	if (!force && !hasAnim)
	{
		return;
	}
	const bool shpOnly = this->pTechno
		&& this->pTechno->WhatAmI() == AbstractType::Unit
		&& stage.Anim.StartFrame > 0;
	this->StartActionAnim(stage.Anim, shpOnly);
}

void SkillStatus::FinishStage(const SkillTypeData* data, const SkillStageData& stage,
	CellStruct cell, TargetClass target, bool spawnConsume, bool hooksBeforeEffects)
{
	if (!data)
	{
		return;
	}
	if (hooksBeforeEffects)
	{
		this->ApplyStageHooks(data, stage.Hooks, false, target, cell, stage.Settings);
	}
	this->ApplySpawnEnd(data, stage.Spawns, cell, spawnConsume,
		stage.KillOccupying, stage.SpawnOnTerrains);
	const bool hasImmediateSpawn = std::any_of(stage.Spawns.begin(), stage.Spawns.end(),
		[](const SkillSpawnData& s) { return s.Interval <= 0 && !s.Type.empty(); });
	if (spawnConsume && !hasImmediateSpawn)
	{
		uint64_t readyOwner = 0;
		if (this->ReadyTicket.TryConsumeOnce(
			data->Id, this->HasReadyNext(data->Id), readyOwner))
		{
			this->MarkReadyOwnerConsumed(readyOwner, data->Id);
		}
	}
	this->ApplyRemoveEffectsEnd(stage);
	this->ApplyGrantTechs(stage);
	this->ApplyBuildingEffect(data, stage, target, cell);
	this->ApplyOwnerTransfer(data, stage, target, cell);
	if (!hooksBeforeEffects)
	{
		this->ApplyStageHooks(data, stage.Hooks, false, target, cell, stage.Settings);
	}
}

void SkillStatus::ApplyCommandLink(const SkillTypeData* data, const SkillStageData& stage,
	uint8_t targetKind, CellStruct cell, TargetClass target)
{
	// CommandLink AE coupling intentionally omitted in standalone Phobos port.
	(void)data;
	(void)stage;
	(void)targetKind;
	(void)cell;
	(void)target;
}

void SkillStatus::StartCast(const SkillTypeData* data, uint8_t targetKind,
	CellStruct cell, TargetClass target, bool autoCast)
{
	if (!data || !this->pTechno)
	{
		return;
	}
	this->ApplyStageTarget(data, data->Cast, targetKind, target, cell);

	this->ApplyTeleport(data, data->Cast, cell);

	// Instant cast: apply every configured cast effect once.
	if (data->Cast.Duration <= 0)
	{
		this->ApplyCommandLink(data, data->Cast, targetKind, cell, target);
		this->ApplyStageHooks(data, data->Cast.Hooks, true, target, cell, data->Cast.Settings);
		for (const SkillChannelWeaponData& weapon : data->Cast.Weapons)
		{
			this->ApplyWeaponEffect(data, weapon.Weapon, target, cell, data->Cast.Settings);
		}
		for (const SkillChannelAttachData& effect : data->Cast.AttachEffects)
		{
			this->ApplyAttachEffect(data, effect.SingleEffectList, target, cell, data->Cast.Settings);
		}
		this->FinishStage(data, data->Cast, cell, target, true, true);
		if (!this->Pending.Active)
		{
			this->ReadyTicket.Reset();
		}
		this->QueueNext(data, targetKind, cell, target);
		return;
	}

	this->BeginStage(PendingCastPhase::Cast, data, data->Cast, this->Pending.Cast,
		targetKind, cell, target, autoCast, true);
	this->StartStageAnim(data->Cast, false);
}
void SkillStatus::StartChannel(const SkillTypeData* data, uint8_t targetKind,
	CellStruct cell, TargetClass target, bool autoCast)
{

	if (!data || !this->pTechno)
	{
		return;
	}
	this->ApplyStageTarget(data, data->Channel, targetKind, target, cell);

	this->ApplyTeleport(data, data->Channel, cell);

	if (!data->Channel.Infinite && data->Channel.Duration <= 0)
	{
		this->ApplyCommandLink(data, data->Channel, targetKind, cell, target);
		this->ApplyStageHooks(data, data->Channel.Hooks, true, target, cell, data->Channel.Settings);
		this->FinishStage(data, data->Channel, cell, target, false, false);
		this->StartCast(data, targetKind, cell, target, autoCast);
		return;
	}
	this->BeginStage(PendingCastPhase::Channel, data, data->Channel, this->Pending.Channel,
		targetKind, cell, target, autoCast, true);
	this->StartStageAnim(data->Channel, false);
}
void SkillStatus::StopActionAnim()
{
	if (this->pTechno)
	{
		g_ActiveActionStatus.erase(this->pTechno);
	}
	this->ActionLoop = false;
	this->ActionOneShot = false;
	this->ActionOneShotTimer = 0;
	this->ActionActive = false;
	this->ActionSHP = false;
}

int SkillStatus::GetSHPBodyFrame(TechnoClass* unit) const
{
	if (!this->ActionActive || !this->ActionSHP || !unit)
	{
		return -1;
	}

	UnitTypeClass* type = abstract_cast<UnitTypeClass*>(unit->GetTechnoType());
	const int facings = this->ActionFacings > 0
		? this->ActionFacings
		: (type && type->Facings > 0 ? type->Facings : 8);

	// Vehicle SHP facing: north = 0, clockwise. No infantry DirTable offset.
	const int facing = std::clamp(
		static_cast<int>(unit->PrimaryFacing.Current().Raw) * facings / 65536,
		0, facings - 1);

	int frameOffset = this->ActionFrameRate > 0
		? this->ActionElapsed / this->ActionFrameRate
		: 0;
	if (this->ActionLoop)
	{
		frameOffset %= this->ActionFramesPerFacing;
	}
	else
	{
		frameOffset = std::clamp(frameOffset, 0, this->ActionFramesPerFacing - 1);
	}
	return this->ActionStartFrame + facing * this->ActionFramesPerFacing + frameOffset;
}
int SkillStatus::GetInfantryActionFrame(InfantryClass* infantry) const
{
	if (!this->ActionActive || this->ActionSHP || !infantry)
	{
		return -1;
	}

	if (this->ActionCountFrames <= 0)
	{
		return -1;
	}

	int frameOffset = this->ActionFrameRate > 0
		? this->ActionElapsed / this->ActionFrameRate
		: 0;
	if (this->ActionLoop)
	{
		frameOffset %= this->ActionCountFrames;
	}
	else
	{
		frameOffset = std::clamp(frameOffset, 0, this->ActionCountFrames - 1);
	}

	// Exactly the vanilla Sequence frame formula:
	// StartFrame + DirTable[dir] * FacingMultiplier + (Animation % CountFrames)
	const DirStruct facing = infantry->PrimaryFacing.Current();
	int dir = (((facing.Raw >> 10) + 1) >> 1) & 0x1F;
	static const int* directionTable = reinterpret_cast<const int*>(0x7EAEFC);
	const int directionValue = directionTable[dir];
	return this->ActionStartFrame + directionValue * this->ActionFacingMultiplier + frameOffset;
}
bool SkillStatus::StartEngineApproach(AbstractClass* target)
{
	if (!this->pTechno || !target)
	{
		return false;
	}

	FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
	if (!foot)
	{
		return false;
	}

	// ApproachTarget is a virtual at FootClass vtable +0x53C.
	// UnitClass, InfantryClass and AircraftClass all provide an override.
	uintptr_t* vtable = *reinterpret_cast<uintptr_t**>(this->pTechno);
	if (!vtable)
	{
		return false;
	}

	using ApproachTargetFn = void(__thiscall*)(TechnoClass*, bool);
	ApproachTargetFn approachTarget = reinterpret_cast<ApproachTargetFn>(vtable[0x53C / 4]);
	if (!approachTarget)
	{
		return false;
	}

	AbstractClass* oldTarget = this->pTechno->Target;
	this->pTechno->Target = target;
	this->Pending.Phase = PendingCastPhase::EngineApproach;
	this->Pending.IssuingCommand = true;
	// Normal attack call sites pass 0 to ApproachTarget.
	approachTarget(this->pTechno, false);
	this->Pending.IssuingCommand = false;
	// ApproachTarget needs unit->Target to choose the firing point, but the
	// skill must not turn this into the unit's own weapon target.
	this->pTechno->Target = oldTarget;

	return true;
}
void SkillStatus::MoveAwayFromTarget(const CellStruct& targetCell, int desiredRange)
{
	if (!this->pTechno || desiredRange <= 0)
	{
		return;
	}

	TechnoTypeClass* type = this->pTechno->GetTechnoType();
	if (!type || !abstract_cast<FootClass*>(this->pTechno))
	{
		this->CancelPendingCast();
		return;
	}

	const CellStruct myCell = CellClass::Coord2Cell(this->pTechno->GetCoords());
	const int radius = desiredRange;
	CellStruct bestCell{};
	bool found = false;
	long long bestDistance = 0;

	for (CellSpreadEnumerator it(static_cast<size_t>(radius)); it; ++it)
	{
		const CellStruct offset = *it;
		if (std::abs(offset.X) != radius && std::abs(offset.Y) != radius)
		{
			continue;
		}

		CellStruct candidate = targetCell;
		candidate.X = static_cast<short>(targetCell.X + offset.X);
		candidate.Y = static_cast<short>(targetCell.Y + offset.Y);
		CellClass* cell = MapClass::Instance.TryGetCellAt(candidate);
		if (!cell || !cell->IsClearToMove(type->SpeedType, false, false, -1, type->MovementZone, -1, cell->ContainsBridge()))
		{
			continue;
		}

		const CoordStruct pos = CellClass::Cell2Coord(candidate);
		const CoordStruct myPos = this->pTechno->GetCoords();
		const long long dx = static_cast<long long>(pos.X) - myPos.X;
		const long long dy = static_cast<long long>(pos.Y) - myPos.Y;
		const long long distance = dx * dx + dy * dy;
		if (!found || distance < bestDistance)
		{
			bestCell = candidate;
			bestDistance = distance;
			found = true;
		}
	}

	if (!found)
	{

		this->CancelPendingCast();
		return;
	}

	this->Pending.MoveCell = bestCell;
	this->Pending.Phase = PendingCastPhase::Retreating;
	if (CellClass* pTargetCell = MapClass::Instance.TryGetCellAt(bestCell))
	{
		this->IssueSimMoveTo(pTargetCell);
	}

}
void SkillStatus::ProcessPendingCast()
{
	if (!this->Pending.IsActive() || !this->pTechno)
	{
		return;
	}

	// Re-apply the context captured when the cast was queued (channel/slot/force-fire
	// survive Windup/aim/approach delays, so Pay spends that exact channel).
	SkillCastContextScope castScope(this->Ctx, this->Pending.Ctx);

	SkillTypeData* data = SkillTypeRegistry::Get(this->Pending.SkillId);
	if (!data)
	{
		this->CancelPendingCast();
		return;
	}

	if (this->Pending.Kind == 2 && data->SpawnType.empty())
	{
		ObjectClass* target = this->Pending.Target.As_Object();
		if (!target || !target->IsAlive || target->InLimbo)
		{
			this->ClearEngineTarget(true);
			this->CancelPendingCast();
			return;
		}
		this->Pending.Cell = CellClass::Coord2Cell(target->GetCoords());
	}

	switch (this->Pending.Phase)
	{
	case PendingCastPhase::None:
		return;

	case PendingCastPhase::Cast:
		--this->Pending.Cast.Timer;
		this->TickStageRuntime(data, data->Cast, this->Pending.Cast, this->Pending.Target, this->Pending.Cell, true);
		if (this->Pending.Cast.Timer <= 0)
		{
			this->FinishStage(data, data->Cast, this->Pending.Cell,
				this->Pending.Target, true, true);
			this->QueueNext(data, this->Pending.Kind, this->Pending.Cell,
				this->Pending.Target);
			this->CancelPendingCast();
		}
		return;

	case PendingCastPhase::Channel:
	{
		const bool infiniteChannel = data->Channel.Infinite;
		if (!infiniteChannel)
		{
			--this->Pending.Channel.Timer;
		}
		this->TickStageRuntime(data, data->Channel, this->Pending.Channel, this->Pending.Target, this->Pending.Cell, false);
		if (!infiniteChannel && this->Pending.Channel.Timer <= 0)
		{
			const PendingCastData pending = this->Pending;
			this->FinishStage(data, data->Channel, pending.Cell,
				pending.Target, false, false);
			this->CancelPendingCast(true, true);
			this->StartCast(data, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
			if (!this->Pending.IsActive())
			{
				this->ReadyTicket.Reset();
			}
		}
		return;
	}

	case PendingCastPhase::Windup:
	{
		this->TickStageRuntime(data, data->Windup, this->Pending.Windup, this->Pending.Target, this->Pending.Cell, false);
		if (--this->Pending.Windup.Timer > 0)
		{
			return;
		}
		const PendingCastData pending = this->Pending;
		this->FinishStage(data, data->Windup, pending.Cell,
			pending.Target, false, true);
		this->CancelPendingCast(true, true);
		if (!this->CanCast(pending.SkillId) || !this->Pay(data))
		{
			this->ReadyTicket.Reset();
			return;
		}
		this->StartChannel(data, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
		if (!this->Pending.IsActive())
		{
			this->ReadyTicket.Reset();
		}
		return;
	}

	case PendingCastPhase::RangeApproach:
	{
		if (!this->IsInRangeForSkill(data, this->Pending.Cell, data->Range, data->MinRange))
		{
			FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
			if (foot && !foot->Destination
				&& (foot->CurrentMission == Mission::Stop || foot->CurrentMission == Mission::Guard))
			{
				AbstractClass* moveDest = this->Pending.Kind == 2
					? this->Pending.Target.As_Object() : nullptr;
				if (!moveDest)
				{
					moveDest = MapClass::Instance.TryGetCellAt(this->Pending.Cell);
				}
				this->IssueSimMoveTo(moveDest);
			}
			return;
		}

		FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
		if (!data->OpportunityFire)
		{
			if (foot)
			{
				foot->StopMoving();
			}
			if (!this->Pending.AutoCast)
			{
				this->pTechno->Guard();
			}
		}

		const PendingCastData pending = this->Pending;
		this->CancelPendingCast(true, true);
		this->ExecuteCast(pending.SkillId, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
		if (!this->Pending.IsActive())
		{
			this->ReadyTicket.Reset();
		}
		return;
	}

	case PendingCastPhase::EngineApproach:
	{
		if (this->IsTooCloseForSkill(data, this->Pending.Cell, data->MinRange))
		{
			AbstractClass* target = this->Pending.Target.As_Object();
			if (!target)
			{
				target = MapClass::Instance.GetCellAt(this->Pending.Cell);
			}
			this->StartEngineApproach(target);
			return;
		}

		FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
		if (!this->IsInRangeForSkill(data, this->Pending.Cell, data->Range, data->MinRange))
		{
			return;
		}

		if (data->OpportunityFire)
		{
			const PendingCastData pending = this->Pending;
			this->CancelPendingCast(true, true);
			this->ExecuteCast(pending.SkillId, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
			if (!this->Pending.IsActive())
			{
				this->ReadyTicket.Reset();
			}
			return;
		}

		if (foot && foot->Destination)
		{
			return;
		}

		if (foot)
		{
			foot->StopMoving();
		}

		const PendingCastData pending = this->Pending;
		this->CancelPendingCast(true, true);
		if (!pending.AutoCast)
		{
			this->pTechno->Guard();
		}
		this->ExecuteCast(pending.SkillId, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
		if (!this->Pending.IsActive())
		{
			this->ReadyTicket.Reset();
		}
		return;
	}

	case PendingCastPhase::Aiming:
	{
		const bool tooClose = this->IsTooCloseForSkill(data, this->Pending.Cell, data->MinRange);
		const bool inRange = !tooClose
			&& this->IsInRangeForSkill(data, this->Pending.Cell, data->Range, data->MinRange);
		if (inRange)
		{
			this->UpdateAim(data, this->Pending.Kind, this->Pending.Cell, this->Pending.Target);
		}
		const auto step = SkillLogic::EvaluateAimingPhaseStep(
			tooClose, inRange,
			inRange && this->IsAimingReady(data, this->Pending.Kind, this->Pending.Cell, this->Pending.Target));
		switch (step)
		{
		case SkillLogic::AimingStepAction::Retreat:
			this->MoveAwayFromTarget(this->Pending.Cell, data->MinRange + 1);
			return;
		case SkillLogic::AimingStepAction::RepositionToRange:
			this->Pending.Phase = PendingCastPhase::RangeMove;
			this->MoveToRange(this->Pending.Cell, data->Range);
			return;
		case SkillLogic::AimingStepAction::KeepAiming:
			return;
		case SkillLogic::AimingStepAction::ReadyToExecute:
		{
			const PendingCastData pending = this->Pending;
			this->CancelPendingCast(true, true);
			this->ExecuteCast(pending.SkillId, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
			if (!this->Pending.IsActive())
			{
				this->ReadyTicket.Reset();
			}
			return;
		}
		}
		return;
	}

	case PendingCastPhase::Retreating:
	{
		FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
		const bool stillMoving = foot && (foot->CurrentMission == Mission::Move || foot->Destination);
		const auto step = SkillLogic::EvaluateRetreatingPhaseStep(
			this->IsTooCloseForSkill(data, this->Pending.Cell, data->MinRange),
			stillMoving);
		if (step == SkillLogic::RetreatingStepAction::ContinueRetreat)
		{
			if (!stillMoving)
			{
				this->MoveAwayFromTarget(this->Pending.Cell, data->MinRange + 1);
			}
			return;
		}
		if (step == SkillLogic::RetreatingStepAction::WaitFinishMove)
		{
			return;
		}
		this->Pending.Phase = PendingCastPhase::RangeMove;
		[[fallthrough]];
	}

	case PendingCastPhase::RangeMove:
	{
		if (this->IsTooCloseForSkill(data, this->Pending.Cell, data->MinRange))
		{
			this->MoveAwayFromTarget(this->Pending.Cell, data->MinRange + 1);
			return;
		}

		if (this->IsInRangeForSkill(data, this->Pending.Cell, data->Range, data->MinRange))
		{
			const PendingCastData pending = this->Pending;
			if (!pending.AutoCast)
			{
				this->pTechno->Guard();
			}
			this->CancelPendingCast(true, true);
			this->ExecuteCast(pending.SkillId, pending.Kind, pending.Cell, pending.Target, pending.AutoCast);
			if (!this->Pending.IsActive())
			{
				this->ReadyTicket.Reset();
			}
			return;
		}

		FootClass* foot = abstract_cast<FootClass*>(this->pTechno);
		if (!foot || foot->CurrentMission == Mission::Stop || foot->CurrentMission == Mission::Guard)
		{
			this->MoveToRange(this->Pending.Cell, data->Range);
		}
		return;
	}
	}
}
