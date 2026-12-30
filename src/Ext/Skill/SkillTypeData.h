#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <WeaponTypeClass.h>
#include <Ext/Skill/SkillFilterData.h>
#include <Ext/Skill/SkillPlacement.h>


enum class SkillType : int
{
	Self = 0,
	Target = 1,
	Production = 2,
	Factory = 3
};

enum class SkillRequireMode : int
{
	All = 0,
	Any = 1
};

enum class SkillEffectTargetType : int
{
	Auto = 0,
	Self = 1,
	Target = 2
};

enum class SkillNextMode
{
	Auto,
	Ready
};

enum class SkillBuildingEffect
{
	None = 0,
	EngineerCapture = 1,
	SpyInfiltrate = 2
};

enum class SkillOwnerTransfer
{
	None = 0,
	ToCaster = 1,
	ToTarget = 2
};

enum class SkillNextTarget
{
	Keep,
	Retarget,
	Self
};

enum class SkillHouseFilter : int
{
	Owner = 0,
	Allies,
	Team,
	Enemy,
	Neutral,
};

enum class SkillSelectCaster
{
	All,
	Nearest
};

enum class SkillPreviewOrigin : int
{
	Cursor = 0,
	Unit = 1,
	Record = 2
};

enum class SkillProductionMode : int
{
	Effect = 0,
	Building = 1
};

enum class SkillFactoryDoor : int
{
	Auto = 0,
	Ground = 1,
	Air = 2
};

struct FactoryAnimData
{
	std::string Anim{};
	std::string AnimDamaged{};
	int ZAdjust = 0;
	int YSort = 0;

	bool IsValid() const
	{
		return !Anim.empty();
	}
};

struct SkillFactoryData
{
	std::string UnitType{};
	CellStruct SpawnCell{};
	int SpawnHeight = 0; // lepton，叠加在 SpawnCell 的地面 Z 上
	CoordStruct ExitFLH{};
	int MoveTime = 0;
	int SpawnInitialDelay = 0;
	int SpawnFacing = 64;
	bool MoveToExit = true;
	bool CreateAtRally = false;
	std::string CreatePointAnim{};
	std::string RallyPointAnim{};
	int ArcHeight = 0;
	double ArcPeakPercent = 50.0;
	int DoorTime = 0;
	bool HideBody = false;
	bool HideBib = false;
	bool HideIdleAnim = false;
	SkillFactoryDoor Door = SkillFactoryDoor::Auto;
	std::vector<std::string> AttachEffects{};
	FactoryAnimData GroundUnder{};
	FactoryAnimData GroundOver{};
	FactoryAnimData AirUnder{};
	FactoryAnimData AirOver{};
};

enum class SkillProductionState : int
{
	Idle = 0,
	Producing = 1,
	OnHoldManual = 2,
	OnHoldNoFunds = 3,
	Ready = 4,
	Placing = 5
};

enum class SkillProductionPayment : int
{
	Upfront = 0,
	PerStep = 1
};
enum class SkillOnFail : int
{
	Hide = 0,
	Disable = 1
};

/// <summary>
/// 一个 [SkillXxx] 段的静态定义。没有全局注册表顺序，Id 由段名确定性派生。
/// </summary>
struct SkillActionAnimData
{
	std::string Seq{};
	int SeqStartFrame = 0;
	int SeqCountFrames = 0;
	int SeqFacingMultiplier = 0;
	int StartFrame = 0;
	int FramesPerFacing = 0;
	int Facings = 0;
	int FrameRate = 1;
	bool Loop = false;
	int LoopInterval = 0;
};

struct SkillChannelWeaponData
{
	WeaponTypeClass* Weapon = nullptr;
	int Interval = 0;
};

struct SkillChannelAttachData
{
	std::string Effect{};
	std::vector<std::string> SingleEffectList{};
	int Interval = 0;
};

struct SkillSpawnData
{
	std::string Type{};
	std::vector<std::string> AttachEffects{};
	int Interval = 0;
	Mission ForceMission = Mission::None;
};

struct SkillWeaponSettings
{
	SkillEffectTargetType TargetType = SkillEffectTargetType::Auto;
	bool IsOnTurret = false;
	bool OmniFire = false;
	CoordStruct FireFLH = CoordStruct::Empty;
	bool FireFLHSpecified = false;
	CoordStruct TargetFLH = CoordStruct::Empty;
	bool FireToTarget = false;
};

struct SkillEffectSettings
{
	SkillWeaponSettings Weapon{};
	SkillEffectTargetType AttachEffectTargetType = SkillEffectTargetType::Auto;
};
struct SkillStageHooks
{
	std::vector<WeaponTypeClass*> StartWeapons{};
	std::vector<std::string> StartAttachEffects{};
	std::vector<WeaponTypeClass*> EndWeapons{};
	std::vector<std::string> EndAttachEffects{};
};
enum class SkillAvailability : int
{
	Available = 0,
	Disable = 1,
	Hide = 2
};

class TechnoTypeClass;
class TechnoClass;
class BuildingTypeClass;

struct SkillOwnedTypeCount
{
	std::string Type{};
	int Minimum = 1;
	mutable TechnoTypeClass* Resolved = nullptr;
	mutable bool IsResolved = false;
};

struct SkillPrerequisiteItem
{
	int Generic = 0; // -1..-6 for POWER/FACTORY/BARRACKS/RADAR/TECH/PROC, 0 for specific building
	std::string UpperName{};
	mutable BuildingTypeClass* Type = nullptr;
	mutable BuildingTypeClass* CoreType = nullptr;
	mutable bool Resolved = false;
};

struct SkillAvailabilityConditions
{
	std::vector<std::string> WithTechs{};
	std::vector<std::string> WithoutTechs{};
	std::vector<int> WithTechStacks{};
	std::vector<int> WithoutTechStacks{};
	std::vector<std::string> WithPrerequisites{};
	std::vector<std::string> WithoutPrerequisites{};
	mutable std::vector<TechnoTypeClass*> ResolvedWithPrerequisites{};
	mutable std::vector<TechnoTypeClass*> ResolvedWithoutPrerequisites{};
	mutable bool PrerequisitesResolved = false;
	std::vector<SkillOwnedTypeCount> WithOwnedTypeCounts{};
	std::vector<SkillOwnedTypeCount> WithoutOwnedTypeCounts{};
	std::vector<std::string> WithAttachEffects{};
	std::vector<std::string> WithoutAttachEffects{};
	std::vector<std::string> WithMarks{};
	std::vector<std::string> WithoutMarks{};
	bool BelowVeteran = false;
	bool BelowElite = false;

	void EnsureTypesResolved() const;

	bool Empty() const
	{
		return WithTechs.empty() && WithoutTechs.empty()
			&& WithPrerequisites.empty() && WithoutPrerequisites.empty()
			&& WithOwnedTypeCounts.empty() && WithoutOwnedTypeCounts.empty()
			&& WithAttachEffects.empty() && WithoutAttachEffects.empty()
			&& WithMarks.empty() && WithoutMarks.empty()
			&& !BelowVeteran && !BelowElite;
	}

	bool UsesAttachEffects() const
	{
		return !WithAttachEffects.empty() || !WithoutAttachEffects.empty();
	}

	bool UsesMarks() const
	{
		return !WithMarks.empty() || !WithoutMarks.empty();
	}

	bool UsesTechs() const
	{
		return !WithTechs.empty() || !WithoutTechs.empty();
	}

	bool UsesVeterancy() const
	{
		return BelowVeteran || BelowElite;
	}

	bool UsesInventory() const
	{
		return !WithPrerequisites.empty() || !WithoutPrerequisites.empty()
			|| !WithOwnedTypeCounts.empty() || !WithoutOwnedTypeCounts.empty();
	}
};
struct SkillStageData
{
	int Duration = 0;
	bool Infinite = false;
	int SetTarget = -1; // -1=inherit Skill.SetTarget, 0=no, 1=yes
	int TeleportDistance = -1;
	bool TeleportEnabled = false;
	SkillActionAnimData Anim{};
	SkillStageHooks Hooks{};
	std::vector<SkillChannelWeaponData> Weapons{};
	std::vector<SkillChannelAttachData> AttachEffects{};
	std::vector<SkillChannelAttachData> RemoveEffects{};
	std::vector<SkillSpawnData> Spawns{};
	std::string CommandLinkSkill{};
	std::string PreviewBuilding{};
	bool PreviewBuildingOnTerrainsSet = false;
	FoundationTerrainMode PreviewBuildingOnTerrains = FoundationTerrainMode::Default;
	int PreviewSHPOpacity = 75;
	int PreviewBuildingOpacity = 75;
	std::string PreviewSHP{};
	std::string PreviewShards{};
	std::string PreviewPalette{};
	int PreviewHigh = 0;
	int PreviewLow = 0;
	int PreviewFacings = 1;
	int PreviewAnimLength = 1;
	int PreviewShardSpacing = 1;
	SkillPreviewOrigin PreviewOrigin = SkillPreviewOrigin::Cursor;
	int AnimRate = 1;
	std::vector<std::string> GrantTechs{};
	std::vector<std::string> RemoveTechs{};
	std::vector<int> GrantTechStacks{};
	std::vector<int> RemoveTechStacks{};
	SkillBuildingEffect BuildingEffect = SkillBuildingEffect::None;
	SkillOwnerTransfer OwnerTransfer = SkillOwnerTransfer::None;
	bool KillOccupying = false;
	int PlacementWaitFrames = 0;
	FoundationTerrainMode SpawnOnTerrains = FoundationTerrainMode::Default;
	SkillEffectSettings Settings{};
};
struct SkillTypeData
{
	uint64_t Id = 0; // 段名 canonical 后的 64-bit FNV-1a，跨端/存档稳定
	std::string ID{};
	std::string Name{};
	std::string Description{};
	std::vector<std::string> Marks{};
	std::vector<int> Versus{ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
	std::map<std::string, int> VersusCustom{};

	SkillType Type = SkillType::Self;
	bool AllowGround = false;
	bool AllowAir = true;
	bool AllowGroundTarget = true;
	bool UseOnSelf = false;
	bool SetTarget = false;
	bool RecordClickPoint = false;
	bool UseRecordedPoint = false;
	bool UseRecordedPointForRange = false;
	bool FireOnce = false;
	bool SubjectToCliffs = false;
	bool SubjectToWalls = false;
	std::vector<LandType> NotAffectLands{};
	bool IsLandBlocked(LandType land) const
	{
		return std::find(this->NotAffectLands.begin(), this->NotAffectLands.end(), land)
			!= this->NotAffectLands.end();
	}
	int Range = 0;
	int MinRange = 0;
	bool GlobalRange = false;
	bool HasDesignatorRange = false;
	int DesignatorRange = 0;
	std::vector<std::string> Designators{};
	bool AnyDesignator = false;
	std::vector<SkillHouseFilter> DesignatorHouses{ SkillHouseFilter::Owner };
	bool HasInhibitorRange = false;
	int InhibitorRange = 0;
	std::vector<std::string> Inhibitors{};
	bool AnyInhibitor = false;
	std::vector<SkillHouseFilter> InhibitorHouses{ SkillHouseFilter::Enemy };
	bool HasAdjacentRange = false;
	int AdjacentRange = 0;
	bool ApproachTarget = false;
	bool OpportunityFire = false;
	SkillSelectCaster SelectCaster = SkillSelectCaster::All;
	std::string NextSkill{};
	int NextCount = 1;
	int NextDelay = 0;
	SkillNextTarget NextTarget = SkillNextTarget::Keep;
	SkillNextMode NextMode = SkillNextMode::Auto;
	std::string SpawnType{};
	std::vector<std::string> SpawnAttachEffects{};

	int ProductionDuration = 0;
	bool ProductionDurationGlobal = false;
	float ProductionBuildTimeMultiplier = 1.0f;
	SkillProductionMode ProductionMode = SkillProductionMode::Effect;
	SkillProductionPayment ProductionPayment = SkillProductionPayment::Upfront;
	std::string ProductionBuildingType{};
	std::string QueueName{};
	std::vector<std::string> ProductionAttachEffects{};
	SkillFactoryData Factory{};
	int InitialCooldown = 0;
	int Cooldown = 0;
	int InitialCharges = 0;
	int MaxCharges = 0;
	int ChargeTime = 0;

	bool CostDynamic = false;
	bool Queueable = false;
	bool DrawIndicatorLine = false;
	int CostMoney = 0;
	int CostHealth = 0;
	int CostAmmo = 0;
	std::string CostCounter{};
	int CostCounterAmount = 1;
	std::vector<std::string> CostCounterMarks{};
	std::vector<int> CostCounterAmounts{};
	bool CostCounterOr = false;

	SkillStageData Windup{};
	SkillStageData Cast{};
	SkillStageData Channel{};
	SkillAvailabilityConditions HideConditions{};
	SkillAvailabilityConditions DisableConditions{};
	SkillAvailabilityConditions EnableConditions{};
	SkillAvailability DefaultAvailability = SkillAvailability::Available;

	std::string CursorInRange = "Attack";
	std::string CursorOutOfRange = "AttackOutOfRange";
	std::string CursorNoCast = "NoMove";
	std::string FailSound{};
	std::string FailEva{};
	int PreviewRange = 0;
	bool RangeCircle = false;
	bool RangeCircleCombine = false;
	bool AutoCast = false;
	bool AutoCastDefaultEnabled = true;
	bool AutoCastForAI = false;
	int AutoCastRange = 0;
	int AutoCastInterval = 15;
	FilterData AutoCastTargetFilter{};
	FilterData TargetFilter{};
	bool Repeat = false;

	std::vector<std::vector<std::string>> PrerequisiteLists{};
	std::vector<std::string> PrerequisiteOverrides{};
	std::vector<std::string> PrerequisiteNegatives{};
	std::vector<std::vector<SkillPrerequisiteItem>> ParsedPrerequisiteLists{};
	std::vector<SkillPrerequisiteItem> ParsedPrerequisiteOverrides{};
	std::vector<SkillPrerequisiteItem> ParsedPrerequisiteNegatives{};
	std::vector<std::string> RequireAE{};
	std::vector<std::string> RequireMark{};
	SkillRequireMode RequireMode = SkillRequireMode::All;
	SkillOnFail OnFail = SkillOnFail::Hide;

	bool HasPrerequisites = false;
	bool HasAvailabilityConditions = false;
	bool UsesAttachEffectAvailability = false;
	bool UsesMarkAvailability = false;
	bool UsesTechAvailability = false;
	bool UsesAttachConditions = false;
	bool UsesVeterancyConditions = false;
	bool UsesInventoryConditions = false;

	mutable uint64_t CachedNextSkillId = 0;
	mutable bool NextSkillIdResolved = false;
	mutable const SkillStageData* CachedPreviewBuildingStage = nullptr;
	mutable bool PreviewBuildingStageResolved = false;
	mutable BuildingTypeClass* CachedStaticPlacementBuilding = nullptr;
	mutable bool StaticPlacementBuildingResolved = false;
	mutable TechnoTypeClass* CachedDynamicCostType = nullptr;
	mutable bool DynamicCostTypeResolved = false;
	mutable BuildingTypeClass* CachedGlobalBuildTimeType = nullptr;
	mutable bool GlobalBuildTimeTypeResolved = false;
	mutable TechnoTypeClass* CachedPreviewTechnoType = nullptr;
	mutable bool PreviewTechnoTypeResolved = false;
	mutable uint32_t CachedCursorInRange = 0;
	mutable uint32_t CachedCursorOutOfRange = 0;
	mutable uint32_t CachedCursorNoCast = 0;
	mutable bool CursorsResolved = false;

	uint64_t GetNextSkillId() const;

	bool HasBuildingEffect() const
	{
		return this->Windup.BuildingEffect != SkillBuildingEffect::None
			|| this->Channel.BuildingEffect != SkillBuildingEffect::None
			|| this->Cast.BuildingEffect != SkillBuildingEffect::None;
	}

	bool HasOwnerTransfer() const
	{
		return this->Windup.OwnerTransfer != SkillOwnerTransfer::None
			|| this->Channel.OwnerTransfer != SkillOwnerTransfer::None
			|| this->Cast.OwnerTransfer != SkillOwnerTransfer::None;
	}

	const SkillStageData& GetAimStage() const
	{
		if (this->Windup.Duration > 0)
		{
			return this->Windup;
		}
		if (this->Channel.Infinite || this->Channel.Duration > 0)
		{
			return this->Channel;
		}
		return this->Cast;
	}

	const SkillEffectSettings& GetAimSettings() const
	{
		return this->GetAimStage().Settings;
	}
};

inline const std::string& ResolveProductionBuildingType(const SkillTypeData* data)
{
	static const std::string empty{};
	if (!data)
	{
		return empty;
	}
	return !data->ProductionBuildingType.empty()
		? data->ProductionBuildingType : data->SpawnType;
}

inline bool IsProductionSkill(const SkillTypeData* data)
{
	return data && (data->Type == SkillType::Production || data->Type == SkillType::Factory);
}

BuildingTypeClass* ResolveSkillPlacementBuildingType(
	const SkillTypeData* data, TechnoClass* caster = nullptr);
TechnoTypeClass* ResolveSkillPreviewTechnoType(
	const SkillTypeData* data, TechnoClass* caster = nullptr);
const SkillStageData* ResolveSkillPreviewBuildingStage(const SkillTypeData* data);
FoundationTerrainMode ResolveSkillPreviewTerrainMode(const SkillTypeData* data);

/// <summary>
/// 自动注册表：任何地方第一次引用段名时，读 [段名] 并登记。
/// 没有 [SkillTypes]，不依赖引用顺序；Id = uppercase(trim(段名)) 的 64-bit FNV-1a。
/// </summary>
class SkillTypeRegistry
{
public:
	/// <summary>引用即注册；段不存在/撞 hash 返回 nullptr。</summary>
	static SkillTypeData* GetOrRegister(const std::string& id);

	static SkillTypeData* Get(uint64_t id);
	static uint64_t GetId(const std::string& id);
	static const std::map<uint64_t, SkillTypeData>& GetAll();
	static bool AnyUsesInventoryConditions() { return _anyUsesInventoryConditions; }
	static void Clear();

private:
	static uint64_t Hash(const std::string& canonicalId);

	inline static std::map<uint64_t, SkillTypeData> _skills{};
	inline static std::map<std::string, uint64_t> _ids{};
	inline static std::set<std::string> _invalidIds{};
	inline static bool _anyUsesInventoryConditions = false;
};
