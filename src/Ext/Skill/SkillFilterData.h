#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include <BulletClass.h>
#include <BulletTypeClass.h>
#include <GeneralStructures.h>
#include <HouseClass.h>
#include <HouseTypeClass.h>
#include <ObjectClass.h>
#include <TechnoClass.h>
#include <TechnoTypeClass.h>

#include <Ext/Skill/SkillIni.h>
#include <Utilities/Stream.h>

enum class FindOrder : int
{
	None = 0,
	Nearest = 1,
	Farthest = 2,
	Random = 3
};

inline FindOrder ParseFindOrder(const std::string& raw, FindOrder def = FindOrder::None)
{
	const std::string key = SkillStr::Upper(SkillStr::TrimCopy(raw));
	if (key == "NONE" || key == "0" || key == "NO")
	{
		return FindOrder::None;
	}
	if (key == "NEAREST" || key == "N" || key == "NEAR" || key == "CLOSE")
	{
		return FindOrder::Nearest;
	}
	if (key == "FARTHEST" || key == "F" || key == "FAR" || key == "REMOTE")
	{
		return FindOrder::Farthest;
	}
	if (key == "RANDOM" || key == "R" || key == "RAND")
	{
		return FindOrder::Random;
	}
	return def;
}

class FilterData
{
public:
	std::vector<std::string> AffectTypes{};
	std::vector<std::string> NotAffectTypes{};

	bool AffectTechno = true;
	bool AffectBuilding = true;
	bool AffectInfantry = true;
	bool AffectUnit = true;
	bool AffectAircraft = true;

	bool AffectBullet = true;
	bool AffectMissile = true;
	bool AffectTorpedo = true;
	bool AffectCannon = true;
	bool AffectBomb = true;

	bool OnlyAffectMyBullet = false;
	bool OnlyAffectBulletShooter = false;
	bool OnlyAffectSpawnOwner = false;

	bool AffectStand = false;
	bool AffectSelf = false;
	bool AffectInAir = true;
	FindOrder SortBy = FindOrder::None;
	std::vector<std::string> NotAffectMarks{};
	std::vector<std::string> OnlyAffectMarks{};

	bool AffectsOwner = true;
	bool AffectsAllies = true;
	bool AffectsEnemies = true;
	bool AffectsCivilian = true;

	bool CheckBuildings = false;
	std::vector<std::string> AuxBuildings{};
	std::vector<std::string> NegBuildings{};

	void Read(const SkillIni::SectionReader& reader, const std::string& title = "")
	{
		AffectTypes = reader.GetStringList(title + "AffectTypes", AffectTypes);
		NotAffectTypes = reader.GetStringList(title + "NotAffectTypes", NotAffectTypes);

		AffectTechno = reader.Get(title + "AffectTechno", AffectTechno);
		AffectBuilding = reader.Get(title + "AffectBuilding", AffectBuilding);
		AffectInfantry = reader.Get(title + "AffectInfantry", AffectInfantry);
		AffectUnit = reader.Get(title + "AffectUnit", AffectUnit);
		AffectAircraft = reader.Get(title + "AffectAircraft", AffectAircraft);
		if (!AffectBuilding && !AffectInfantry && !AffectUnit && !AffectAircraft)
		{
			AffectTechno = false;
		}

		AffectBullet = reader.Get(title + "AffectBullet", AffectBullet);
		AffectMissile = reader.Get(title + "AffectMissile", AffectMissile);
		AffectTorpedo = reader.Get(title + "AffectTorpedo", AffectTorpedo);
		AffectCannon = reader.Get(title + "AffectCannon", AffectCannon);
		AffectBomb = reader.Get(title + "AffectBomb", AffectBomb);
		if (!AffectMissile && !AffectCannon && !AffectBomb)
		{
			AffectBullet = false;
		}

		OnlyAffectMyBullet = reader.Get(title + "OnlyAffectMyBullet", OnlyAffectMyBullet);
		OnlyAffectBulletShooter = reader.Get(title + "OnlyAffectBulletShooter", OnlyAffectBulletShooter);
		OnlyAffectSpawnOwner = reader.Get(title + "OnlyAffectSpawnOwner", OnlyAffectSpawnOwner);

		AffectStand = reader.Get(title + "AffectStand", AffectStand);
		AffectSelf = reader.Get(title + "AffectSelf", AffectSelf);
		AffectInAir = reader.Get(title + "AffectInAir", AffectInAir);

		std::string sortText{};
		if (reader.TryGet(title + "SortBy", sortText))
		{
			SortBy = ParseFindOrder(sortText, SortBy);
		}

		NotAffectMarks = reader.GetStringList(title + "NotAffectMarks", NotAffectMarks);
		OnlyAffectMarks = reader.GetStringList(title + "OnlyAffectMarks", OnlyAffectMarks);

		bool affectsAllies = true;
		if (reader.TryGet(title + "AffectsAllies", affectsAllies))
		{
			AffectsAllies = affectsAllies;
			AffectsOwner = affectsAllies;
		}

		bool affectsOwner = true;
		if (reader.TryGet(title + "AffectsOwner", affectsOwner))
		{
			AffectsOwner = affectsOwner;
		}
		AffectsEnemies = reader.Get(title + "AffectsEnemies", AffectsEnemies);
		AffectsCivilian = reader.Get(title + "AffectsCivilian", AffectsCivilian);

		AuxBuildings = reader.GetStringList(title + "AuxBuildings", AuxBuildings);
		NegBuildings = reader.GetStringList(title + "NegBuildings", NegBuildings);
		CheckBuildings = !AuxBuildings.empty() || !NegBuildings.empty();
	}

	static bool IsCivilianHouse(const HouseClass* pHouse)
	{
		if (!pHouse)
		{
			return true;
		}
		if (pHouse->Defeated)
		{
			return true;
		}
		if (pHouse->Type)
		{
			if (pHouse->Type->MultiplayPassive)
			{
				return true;
			}
			const char* id = pHouse->Type->ID;
			if (_stricmp(id, "Civilian") == 0 || _stricmp(id, "Special") == 0 || _stricmp(id, "Neutral") == 0)
			{
				return true;
			}
		}
		return false;
	}

	bool CanAffectHouse(HouseClass* pHouse, HouseClass* pTargetHouse) const
	{
		if (!pHouse || !pTargetHouse)
		{
			return true;
		}
		if (pTargetHouse == pHouse)
		{
			return AffectsOwner;
		}
		if (IsCivilianHouse(pTargetHouse))
		{
			return AffectsCivilian;
		}
		return pTargetHouse->IsAlliedWith(pHouse) ? AffectsAllies : AffectsEnemies;
	}

	bool CanAffectType(const char* ID) const
	{
		if (!ID || !*ID)
		{
			return false;
		}
		if (!NotAffectTypes.empty())
		{
			for (const std::string& item : NotAffectTypes)
			{
				if (_stricmp(item.c_str(), ID) == 0)
				{
					return false;
				}
			}
		}
		if (AffectTypes.empty())
		{
			return true;
		}
		for (const std::string& item : AffectTypes)
		{
			if (_stricmp(item.c_str(), ID) == 0)
			{
				return true;
			}
		}
		return false;
	}

	bool CanAffectType(AbstractType absType) const
	{
		switch (absType)
		{
		case AbstractType::Building:
			return AffectBuilding;
		case AbstractType::Infantry:
			return AffectInfantry;
		case AbstractType::Unit:
			return AffectUnit;
		case AbstractType::Aircraft:
			return AffectAircraft;
		default:
			return false;
		}
	}

	bool CanAffectType(BulletClass* pBullet) const
	{
		if (!pBullet || !pBullet->Type || !CanAffectType(pBullet->Type->ID))
		{
			return false;
		}
		const BulletTypeClass* bt = pBullet->Type;
		if (bt->Inviso)
		{
			return true;
		}
		if (bt->Arcing)
		{
			return AffectCannon;
		}
		if (bt->Dropping)
		{
			return AffectBomb;
		}
		if (bt->ROT > 0)
		{
			return bt->Level ? AffectTorpedo : AffectMissile;
		}
		return AffectCannon;
	}

	bool CanAffectType(TechnoClass* pTechno) const
	{
		return pTechno && pTechno->GetTechnoType()
			&& CanAffectType(pTechno->GetTechnoType()->ID)
			&& CanAffectType(pTechno->WhatAmI());
	}

	bool CanAffectType(ObjectClass* pObject) const
	{
		if (!pObject)
		{
			return false;
		}
		if (auto* pTechno = abstract_cast<TechnoClass*>(pObject))
		{
			return CanAffectType(pTechno);
		}
		if (auto* pBullet = abstract_cast<BulletClass*>(pObject))
		{
			return CanAffectType(pBullet);
		}
		return false;
	}

	bool HasMarks() const
	{
		return !OnlyAffectMarks.empty() || !NotAffectMarks.empty();
	}

	static bool AnyMarkOverlap(const std::vector<std::string>& filterMarks, const std::vector<std::string>& targetMarks)
	{
		for (const std::string& f : filterMarks)
		{
			for (const std::string& t : targetMarks)
			{
				if (_stricmp(f.c_str(), t.c_str()) == 0)
				{
					return true;
				}
			}
		}
		return false;
	}

	bool OnMark(const std::vector<std::string>& marks) const
	{
		const bool hasWhite = !OnlyAffectMarks.empty();
		const bool hasBlack = !NotAffectMarks.empty();
		return (!hasWhite || (!marks.empty() && AnyMarkOverlap(OnlyAffectMarks, marks)))
			&& (!hasBlack || (marks.empty() || !AnyMarkOverlap(NotAffectMarks, marks)));
	}

	template <typename T>
	bool Serialize(T& stream)
	{
		return stream
			.Process(this->AffectTypes)
			.Process(this->NotAffectTypes)
			.Process(this->AffectTechno)
			.Process(this->AffectBuilding)
			.Process(this->AffectInfantry)
			.Process(this->AffectUnit)
			.Process(this->AffectAircraft)
			.Process(this->AffectBullet)
			.Process(this->AffectMissile)
			.Process(this->AffectTorpedo)
			.Process(this->AffectCannon)
			.Process(this->AffectBomb)
			.Process(this->OnlyAffectMyBullet)
			.Process(this->OnlyAffectBulletShooter)
			.Process(this->OnlyAffectSpawnOwner)
			.Process(this->AffectStand)
			.Process(this->AffectSelf)
			.Process(this->AffectInAir)
			.Process(this->SortBy)
			.Process(this->NotAffectMarks)
			.Process(this->OnlyAffectMarks)
			.Process(this->AffectsOwner)
			.Process(this->AffectsAllies)
			.Process(this->AffectsEnemies)
			.Process(this->AffectsCivilian)
			.Process(this->AuxBuildings)
			.Process(this->NegBuildings)
			.Process(this->CheckBuildings)
			.Success();
	}

	bool Load(PhobosStreamReader& stream, bool /*registerForChange*/)
	{
		return this->Serialize(stream);
	}

	bool Save(PhobosStreamWriter& stream) const
	{
		return const_cast<FilterData*>(this)->Serialize(stream);
	}
};
