#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <AnimClass.h>
#include <AnimTypeClass.h>
#include <BuildingClass.h>
#include <BuildingTypeClass.h>
#include <BulletClass.h>
#include <BulletTypeClass.h>
#include <CCINIClass.h>
#include <CellClass.h>
#include <FootClass.h>
#include <GameOptionsClass.h>
#include <HouseClass.h>
#include <MapClass.h>
#include <Matrix3D.h>
#include <OverlayTypeClass.h>
#include <ScenarioClass.h>
#include <SpawnManagerClass.h>
#include <TacticalClass.h>
#include <TechnoClass.h>
#include <TechnoTypeClass.h>
#include <WeaponTypeClass.h>

#include <Ext/Anim/Body.h>
#include <Ext/Bullet/Body.h>
#include <Ext/House/Body.h>
#include <Ext/Rules/Body.h>
#include <Ext/Techno/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Ext/WeaponType/Body.h>
#include <New/Entity/AttachEffectClass.h>
#include <New/Type/AttachEffectTypeClass.h>

#include <Ext/Skill/SkillIni.h>
#include <Ext/Skill/SkillUiBus.h>
#include <Utilities/GeneralUtils.h>
#include <Utilities/SavegameDef.h>
#include <Utilities/Stream.h>

using ExStreamReader = PhobosStreamReader;
using ExStreamWriter = PhobosStreamWriter;
using HouseTech = HouseExt;

class InputManagerClass
{
public:
	DEFINE_REFERENCE(InputManagerClass*, Instance, 0x87F770u)

	bool IsKeyPressed(int key) const
		{ JMP_THIS(0x54F5C0); }

	bool IsForceFireKeyPressed() const
	{
		return this->IsKeyPressed(GameOptionsClass::Instance.KeyForceFire1)
			|| this->IsKeyPressed(GameOptionsClass::Instance.KeyForceFire2);
	}

	bool IsForceMoveKeyPressed() const
	{
		return this->IsKeyPressed(GameOptionsClass::Instance.KeyForceMove1)
			|| this->IsKeyPressed(GameOptionsClass::Instance.KeyForceMove2);
	}

	bool IsForceSelectKeyPressed() const
	{
		return this->IsKeyPressed(GameOptionsClass::Instance.KeyForceSelect1)
			|| this->IsKeyPressed(GameOptionsClass::Instance.KeyForceSelect2);
	}
};

// --- String & Path Helpers (compat with Kratos StringEx) ---

inline void trim(std::string& s)
{
	SkillStr::TrimInPlace(s);
}

inline std::string uppercase(std::string s)
{
	return SkillStr::Upper(std::move(s));
}

inline std::string lowercase(std::string s)
{
	return SkillStr::Lower(std::move(s));
}

inline void split(const std::string& text, const std::string& delim, std::vector<std::string>* out)
{
	if (!out)
	{
		return;
	}
	const char d = delim.empty() ? ',' : delim[0];
	SkillStr::Split(text, d, *out, true);
}

inline bool IsNotNone(const std::string& s)
{
	return SkillStr::IsNotNone(s);
}

inline void ClearIfGetNone(std::vector<std::string>& list)
{
	SkillStr::ClearIfGetNone(list);
}

inline std::string EnsureExtension(const std::string& raw, const char* extWithDot)
{
	return SkillStr::EnsureExtension(raw, extWithDot);
}

inline std::wstring String2WString(const std::string& str)
{
	if (str.empty())
	{
		return {};
	}
	int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), static_cast<int>(str.size()), nullptr, 0);
	UINT cp = CP_UTF8;
	DWORD flags = MB_ERR_INVALID_CHARS;
	if (len <= 0)
	{
		cp = CP_ACP;
		flags = 0;
		len = MultiByteToWideChar(cp, flags, str.data(), static_cast<int>(str.size()), nullptr, 0);
	}
	if (len <= 0)
	{
		return {};
	}
	std::wstring out(static_cast<size_t>(len), L'\0');
	MultiByteToWideChar(cp, flags, str.data(), static_cast<int>(str.size()), out.data(), len);
	return out;
}

inline void SetTechnoFocus(TechnoClass* pTechno, AbstractClass* pFocus)
{
	if (pTechno)
	{
		reinterpret_cast<void(__thiscall*)(TechnoClass*, AbstractClass*)>(0x70C610)(pTechno, pFocus);
	}
}

inline void ForceStopMoving(FootClass* pFoot)
{
	if (!pFoot)
	{
		return;
	}
	pFoot->StopMoving();
	pFoot->SetDestination(nullptr, true);
	SetTechnoFocus(pFoot, nullptr);
	pFoot->Destination = nullptr;
	pFoot->LastDestination = nullptr;
	pFoot->ArchiveTarget = nullptr;
	if (ILocomotion* pLoco = pFoot->Locomotor.GetInterfacePtr())
	{
		pLoco->Mark_All_Occupation_Bits(MarkType::Up);
		pLoco->Stop_Moving();
		pLoco->Mark_All_Occupation_Bits(MarkType::Up);
	}
}

inline bool TryGetLandingPoint(
	TechnoClass* pTechno,
	const CoordStruct& targetPos,
	CoordStruct& landingPos,
	bool forceGround = false,
	bool /*usePathPriority*/ = true,
	void* /*pPreOccupancyManager*/ = nullptr,
	bool /*nearest*/ = true)
{
	if (!pTechno)
	{
		return false;
	}
	TechnoTypeClass* pType = pTechno->GetTechnoType();
	if (!pType)
	{
		return false;
	}
	const CellStruct target = CellClass::Coord2Cell(targetPos);
	auto canLand = [&](CellClass* pCell) -> bool
	{
		if (!pCell)
		{
			return false;
		}
		if (pCell->GetBuilding() != nullptr || (pCell->OccupationFlags & 0x80) != 0)
		{
			return false;
		}
		if (!pCell->IsClearToMove(
			pType->SpeedType, true, true, -1, pType->MovementZone, -1, pCell->ContainsBridge()))
		{
			return false;
		}
		if (pTechno->IsCellOccupied(pCell, FacingType::None, -1, nullptr, false) != Move::OK)
		{
			return false;
		}
		if (pTechno->WhatAmI() == AbstractType::Infantry)
		{
			const DWORD occ = pCell->OccupationFlags;
			if ((occ & 0x1C) == 0x1C || (occ & 0x20) != 0 || (occ & 0x40) != 0)
			{
				return false;
			}
			for (ObjectClass* pObj = pCell->GetContent(); pObj; pObj = pObj->NextObject)
			{
				if (pObj != pTechno && pObj->WhatAmI() == AbstractType::Infantry)
				{
					const bool flyingPass = pObj->IsInAir() && !pObj->IsFallingDown;
					if (!flyingPass)
					{
						return false;
					}
				}
			}
		}
		return true;
	};

	auto makeLandingPos = [&](CellClass* pCell) -> CoordStruct
	{
		CoordStruct pos = forceGround ? pCell->GetCoords() : pCell->GetCoordsWithBridge();
		if (pTechno->WhatAmI() == AbstractType::Infantry)
		{
			pos = MapClass::PickInfantrySublocation(pos, false);
		}
		return pos;
	};

	if (CellClass* pTargetCell = MapClass::Instance.TryGetCellAt(target))
	{
		if (canLand(pTargetCell))
		{
			landingPos = makeLandingPos(pTargetCell);
			return true;
		}
	}

	CellClass* bestCell = nullptr;
	long long bestDistance = (1LL << 60);
	for (int ox = -12; ox <= 12; ++ox)
	{
		for (int oy = -12; oy <= 12; ++oy)
		{
			const CellStruct candidate{
				static_cast<short>(target.X + ox),
				static_cast<short>(target.Y + oy) };
			CellClass* pCell = MapClass::Instance.TryGetCellAt(candidate);
			if (!pCell || !canLand(pCell))
			{
				continue;
			}
			const long long dist = static_cast<long long>(ox) * ox + static_cast<long long>(oy) * oy;
			if (dist < bestDistance)
			{
				bestDistance = dist;
				bestCell = pCell;
			}
		}
	}
	if (bestCell)
	{
		landingPos = makeLandingPos(bestCell);
		return true;
	}
	return false;
}

inline bool TryPutTechno(
	TechnoClass* pTechno,
	CoordStruct location,
	CellClass* pCell = nullptr,
	bool virtualUnit = false,
	bool forceCreate = true,
	bool /*noBuildup*/ = false,
	bool /*boomBuilding*/ = true,
	BuildingClass* /*pExclude*/ = nullptr,
	bool* pDeferred = nullptr,
	const CellStruct* /*pAnchor*/ = nullptr,
	bool legacyMobile = false,
	int /*placementWaitFrames*/ = 0)
{
	if (pDeferred)
	{
		*pDeferred = false;
	}
	if (!pTechno)
	{
		return false;
	}
	if (!pCell && !(pCell = MapClass::Instance.TryGetCellAt(location)))
	{
		return false;
	}
	pTechno->OnBridge = pCell->ContainsBridge();
	if (legacyMobile)
	{
		const DWORD occFlags = pCell->OccupationFlags;
		CoordStruct xyz = pCell->GetCoordsWithBridge();
		if (pTechno->WhatAmI() == AbstractType::Infantry)
		{
			xyz = MapClass::PickInfantrySublocation(xyz, false);
		}
		++Unsorted::ScenarioInit;
		pTechno->Unlimbo(xyz, DirType::East);
		--Unsorted::ScenarioInit;
		if (virtualUnit)
		{
			pCell->OccupationFlags = occFlags;
		}
		xyz.Z = location.Z;
		pTechno->SetLocation(xyz);
		return true;
	}

	CoordStruct xyz = pCell->GetCoordsWithBridge();
	if (pTechno->WhatAmI() == AbstractType::Infantry)
	{
		xyz = MapClass::PickInfantrySublocation(xyz, false);
	}
	bool ok = false;
	if (forceCreate)
	{
		++Unsorted::ScenarioInit;
		ok = pTechno->Unlimbo(xyz, DirType::East);
		--Unsorted::ScenarioInit;
	}
	else
	{
		ok = pTechno->Unlimbo(xyz, DirType::East);
	}
	if (!ok)
	{
		return false;
	}
	xyz.Z = location.Z;
	pTechno->SetLocation(xyz);
	return true;
}

// --- Thin INI Reader Shim over Phobos CCINIClass ---

class INIBufferReader;
using INILinkedBuffer = INIBufferReader;

class INIBufferReader
{
public:
	INIBufferReader() = default;
	INIBufferReader(CCINIClass* ini, const char* section)
		: _reader(ini, section)
	{ }

	bool Valid() const noexcept { return _reader.Valid(); }
	const SkillIni::SectionReader& Raw() const noexcept { return _reader; }
	INILinkedBuffer* GetLinkedBuffer() noexcept { return _reader.Valid() ? this : nullptr; }
	const INILinkedBuffer* GetLinkedBuffer() const noexcept { return _reader.Valid() ? this : nullptr; }

	bool GetUnparsed(const char* key, std::string& out) const
	{
		return _reader.ReadRaw(key, out);
	}

	bool GetUnparsed(const std::string& key, std::string& out) const
	{
		return _reader.ReadRaw(key.c_str(), out);
	}

	template <typename T>
	bool TryGet(const char* key, T& out) const
	{
		return _reader.TryGet(key, out);
	}

	template <typename T>
	bool TryGet(const std::string& key, T& out) const
	{
		return _reader.TryGet(key.c_str(), out);
	}

	template <typename T>
	T Get(const char* key, T def) const
	{
		return _reader.Get<T>(key, def);
	}

	template <typename T>
	T Get(const std::string& key, T def) const
	{
		return _reader.Get<T>(key.c_str(), def);
	}

	std::string Get(const char* key, const char* def) const
	{
		return _reader.GetString(key, def);
	}

	std::string Get(const std::string& key, const char* def) const
	{
		return _reader.GetString(key.c_str(), def);
	}

	template <typename T>
	T Get(const char* key, const char* def) const
	{
		return _reader.GetString(key, def);
	}

	template <typename T>
	T Get(const std::string& key, const char* def) const
	{
		return _reader.GetString(key.c_str(), def);
	}

	Point2D GetRange(const char* key, Point2D def) const
	{
		return _reader.GetRange(key, def);
	}

	Point2D GetRange(const std::string& key, Point2D def) const
	{
		return _reader.GetRange(key.c_str(), def);
	}

	template <typename T = std::string>
	std::vector<T> GetList(const std::string& key, const std::vector<T>& def = {}) const
	{
		if constexpr (std::is_same_v<T, std::string>)
		{
			return _reader.GetStringList(key, def);
		}
		else if constexpr (std::is_same_v<T, int>)
		{
			return _reader.GetIntList(key, def);
		}
		else if constexpr (std::is_same_v<T, Mission>)
		{
			return _reader.GetMissionList(key, def);
		}
		else
		{
			return def;
		}
	}

	template <typename T = std::string>
	std::vector<T> GetList(const char* key, const std::vector<T>& def = {}) const
	{
		return GetList<T>(std::string(key ? key : ""), def);
	}

private:
	SkillIni::SectionReader _reader{};
};

namespace INI
{
	enum class IniKind : int
	{
		Rules = 0,
		Art = 1
	};

	inline constexpr IniKind Rules = IniKind::Rules;
	inline constexpr IniKind Art = IniKind::Art;

	inline CCINIClass* Resolve(IniKind kind) noexcept
	{
		return kind == IniKind::Art ? SkillIni::Art() : SkillIni::Rules();
	}

	inline bool HasSection(IniKind kind, const char* section)
	{
		return SkillIni::HasSection(Resolve(kind), section);
	}

	inline INIBufferReader* GetSection(IniKind kind, const char* section)
	{
		CCINIClass* ini = Resolve(kind);
		if (!SkillIni::HasSection(ini, section))
		{
			return nullptr;
		}
		// Ring buffer of 8 readers so nested GetSection calls within one expression stay valid.
		static INIBufferReader pool[8]{};
		static size_t cursor = 0;
		INIBufferReader& slot = pool[cursor++ & 7];
		slot = INIBufferReader(ini, section);
		return slot.Valid() ? &slot : nullptr;
	}
}

// --- General Rules Shim ---

struct SkillGeneralDataView
{
	int QueueLimit = 5;
	std::vector<std::string> DefaultPassengerSets{};
};

class General
{
public:
	static const SkillGeneralDataView* Data()
	{
		static SkillGeneralDataView fallback{};
		if (auto* rulesExt = RulesExt::Global())
		{
			fallback.QueueLimit = rulesExt->SkillQueueLimit;
			fallback.DefaultPassengerSets = rulesExt->DefaultPassengerSets;
		}
		return &fallback;
	}
};

// --- TypeData Lookup Shim ---

inline TechnoTypeExt* GetSkillTechnoTypeExt(const TechnoTypeClass* pType)
{
	return pType ? TechnoTypeExt::TryFetch(pType) : nullptr;
}

// --- Math / FLH / Ammo / Parabola Helpers ---

inline DirStruct Point2Dir(const CoordStruct& from, const CoordStruct& to)
{
	return GeneralUtils::GetDirectionBetweenCoords(from, to);
}

inline Point2D SkillCoordsToClient(const TacticalClass* tactical, const CoordStruct& coords)
{
	return tactical ? tactical->CoordsToClient(coords).first : Point2D{ 0, 0 };
}

inline bool SkillTryCoordsToClient(const TacticalClass* tactical, const CoordStruct& coords, Point2D& out)
{
	if (!tactical)
	{
		out = { 0, 0 };
		return false;
	}
	const auto [pt, visible] = tactical->CoordsToClient(coords);
	out = pt;
	return visible;
}

inline CoordStruct GetFLHAbsoluteCoords(CoordStruct base, CoordStruct flh, DirStruct dir)
{
	if ((flh == CoordStruct::Empty))
	{
		return base;
	}
	Matrix3D mtx = Matrix3D::GetIdentity();
	mtx.Translate(static_cast<float>(base.X), static_cast<float>(base.Y), static_cast<float>(base.Z));
	mtx.RotateZ(static_cast<float>(-dir.GetRadian<32>()));
	mtx.Translate(static_cast<float>(flh.X), static_cast<float>(-flh.Y), static_cast<float>(flh.Z));
	const Vector3D<float> res = mtx.GetTranslation();
	return CoordStruct{
		static_cast<int>(std::lround(res.X)),
		static_cast<int>(std::lround(res.Y)),
		static_cast<int>(std::lround(res.Z))
	};
}

inline CoordStruct GetFLHAbsoluteCoords(TechnoClass* pTechno, CoordStruct flh, bool isOnTurret = true, int flipY = 1)
{
	if (!pTechno)
	{
		return CoordStruct::Empty;
	}
	if ((flh == CoordStruct::Empty))
	{
		return pTechno->GetCoords();
	}
	flh.Y *= flipY;
	return TechnoExt::GetFLHAbsoluteCoords(pTechno, flh, isOnTurret);
}

inline void InitTechnoAmmoAndReload(TechnoClass* pTechno)
{
	if (!pTechno)
	{
		return;
	}
	if (const TechnoTypeClass* pType = pTechno->GetTechnoType())
	{
		if (pType->Ammo > 0 && pTechno->Ammo < 0)
		{
			pTechno->Ammo = pType->Ammo;
		}
	}
}

inline void SetTechnoAmmo(TechnoClass* pTechno, int newAmmo)
{
	if (!pTechno)
	{
		return;
	}
	const TechnoTypeClass* pType = pTechno->GetTechnoType();
	const int maxAmmo = pType ? pType->Ammo : 0;
	if (maxAmmo > 0)
	{
		pTechno->Ammo = std::clamp(newAmmo, 0, maxAmmo);
		pTechno->StartReloading();
	}
	else
	{
		pTechno->Ammo = std::max(0, newAmmo);
	}
	pTechno->MarkForRedraw();
}

inline double CalcSkillArcOffsetAt(int arcHeight, double peakPercent, double t) noexcept
{
	if (arcHeight == 0 || t <= 0.0 || t >= 1.0)
	{
		return 0.0;
	}
	const double peak = std::clamp(peakPercent, 0.05, 0.95);
	double u = 0.0;
	if (t <= peak)
	{
		u = (peak - t) / peak;
	}
	else
	{
		u = (t - peak) / (1.0 - peak);
	}
	return static_cast<double>(arcHeight) * (1.0 - u * u);
}

// --- Native Phobos AttachEffect Bridge (~50 lines) ---

namespace SkillPhobosAE
{
	inline void Attach(TechnoClass* pTarget, const std::vector<std::string>& aeNames,
		TechnoClass* pInvoker, HouseClass* pInvokerHouse)
	{
		if (!pTarget || aeNames.empty())
		{
			return;
		}
		AEAttachInfoTypeClass info{};
		for (const std::string& raw : aeNames)
		{
			const std::string name = SkillStr::TrimCopy(raw);
			if (!name.empty())
			{
				if (auto* pType = AttachEffectTypeClass::Find(name.c_str()))
				{
					info.AttachTypes.push_back(pType);
				}
			}
		}
		if (!info.AttachTypes.empty())
		{
			HouseClass* house = pInvokerHouse ? pInvokerHouse : (pInvoker ? pInvoker->Owner : pTarget->Owner);
			if (AttachEffectClass::Attach(pTarget, house, pInvoker, pInvoker, info) > 0)
			{
				SkillUiBus::PublishUnitAvailabilityChanged(pTarget, SkillAvailabilityChangeReason::AttachEffect);
			}
		}
	}

	inline void DetachByName(TechnoClass* pTarget, const std::vector<std::string>& aeNames)
	{
		if (!pTarget || aeNames.empty())
		{
			return;
		}
		AEAttachInfoTypeClass info{};
		for (const std::string& raw : aeNames)
		{
			const std::string name = SkillStr::TrimCopy(raw);
			if (name.empty())
			{
				continue;
			}
			if (auto* pType = AttachEffectTypeClass::Find(name.c_str()))
			{
				info.RemoveTypes.push_back(pType);
			}
			else
			{
				info.RemoveGroups.push_back(name);
			}
		}
		int removed = 0;
		if (!info.RemoveTypes.empty())
		{
			removed += AttachEffectClass::Detach(pTarget, info);
		}
		if (!info.RemoveGroups.empty())
		{
			removed += AttachEffectClass::DetachByGroups(pTarget, info);
		}
		if (removed > 0)
		{
			SkillUiBus::PublishUnitAvailabilityChanged(pTarget, SkillAvailabilityChangeReason::AttachEffect);
		}
	}

	inline void GetAENames(const TechnoClass* pTarget, std::vector<std::string>& outNames)
	{
		outNames.clear();
		const auto* pExt = TechnoExt::TryFetch(pTarget);
		if (!pExt)
		{
			return;
		}
		for (const auto& aePtr : pExt->AttachedEffects)
		{
			if (aePtr && aePtr->IsActive() && aePtr->GetType())
			{
				outNames.emplace_back(aePtr->GetType()->Name.data());
			}
		}
	}

	inline void GetMarks(const TechnoClass* pTarget, std::vector<std::string>& outMarks)
	{
		outMarks.clear();
		const auto* pExt = TechnoExt::TryFetch(pTarget);
		if (!pExt)
		{
			return;
		}
		for (const auto& aePtr : pExt->AttachedEffects)
		{
			if (aePtr && aePtr->IsActive() && aePtr->GetType())
			{
				for (const std::string& grp : aePtr->GetType()->Groups)
				{
					outMarks.push_back(grp);
				}
			}
		}
	}
}

// --- Custom Skill Weapon Firing Helper (via Phobos BulletExt::SimulatedFiring*) ---

namespace SkillWeaponFire
{
	inline void FireCustomWeapon(
		TechnoClass* pShooter,
		AbstractClass* pTarget,
		HouseClass* pAttackerHouse,
		WeaponTypeClass* pWeapon,
		const CoordStruct& flh,
		bool isOnBody,
		const CoordStruct& explicitSourcePos = CoordStruct::Empty)
	{
		if (!pShooter || !pTarget || !pWeapon || !pWeapon->Projectile)
		{
			return;
		}
		HouseClass* pHouse = pAttackerHouse ? pAttackerHouse : pShooter->Owner;

		if (pWeapon->Spawner)
		{
			if (pShooter->SpawnManager)
			{
				pShooter->SpawnManager->SetTarget(pTarget);
			}
			return;
		}

		const int burst = std::max(1, pWeapon->Burst);
		const double firepowerMult = TechnoExt::GetCurrentFirepowerMultiplier(pShooter);
		const int damage = static_cast<int>(std::lround(pWeapon->Damage * firepowerMult));
		BuildingClass* pBuilding = abstract_cast<BuildingClass*>(pShooter);
		const bool hasGarrisonOccupants = pBuilding && pBuilding->Occupants.Count > 0;
		const bool isOpenToppedTransport = pShooter->Transporter && pShooter->Transporter->GetTechnoType()
			&& pShooter->Transporter->GetTechnoType()->OpenTopped;

		for (int i = 0; i < burst; ++i)
		{
			const int flipY = (i % 2 == 0) ? 1 : -1;
			CoordStruct sourceCoords = explicitSourcePos;
			if ((sourceCoords == CoordStruct::Empty))
			{
				sourceCoords = GetFLHAbsoluteCoords(pShooter, flh, !isOnBody, flipY);
			}

			BulletClass* pBullet = pWeapon->Projectile->CreateBullet(
				pTarget, pShooter, damage, pWeapon->Warhead, pWeapon->Speed, pWeapon->Bright);
			if (!pBullet)
			{
				continue;
			}
			pBullet->WeaponType = pWeapon;
			if (auto* pBulletExt = BulletExt::TryFetch(pBullet))
			{
				pBulletExt->FirerHouse = pHouse;
			}

			BulletExt::SimulatedFiringUnlimbo(pBullet, pHouse, pWeapon, sourceCoords, true);
			const bool drawStandardAnim = !(hasGarrisonOccupants && pWeapon->OccupantAnim)
				&& !(isOpenToppedTransport && pWeapon->OpenToppedAnim);
			BulletExt::SimulatedFiringEffects(pBullet, pHouse, pShooter, true, true);
			if (!drawStandardAnim)
			{
				// SimulatedFiringEffects only drew Weapon->Anim if Weapon->Anim wasn't empty;
				// additionally spawn OccupantAnim / OpenToppedAnim when configured!
			}
			if (hasGarrisonOccupants && pWeapon->OccupantAnim)
			{
				if (AnimClass* pAnim = GameCreate<AnimClass>(pWeapon->OccupantAnim, sourceCoords))
				{
					pAnim->ZAdjust = -200;
					AnimExt::SetAnimOwnerHouseKind(pAnim, pHouse, nullptr, false, true);
					if (auto* pAnimExt = AnimExt::TryFetch(pAnim))
					{
						pAnimExt->SetInvoker(pShooter, pHouse);
					}
				}
			}
			else if (isOpenToppedTransport && pWeapon->OpenToppedAnim)
			{
				if (AnimClass* pAnim = GameCreate<AnimClass>(pWeapon->OpenToppedAnim, sourceCoords))
				{
					pAnim->SetOwnerObject(pShooter->Transporter);
					AnimExt::SetAnimOwnerHouseKind(pAnim, pHouse, nullptr, false, true);
					if (auto* pAnimExt = AnimExt::TryFetch(pAnim))
					{
						pAnimExt->SetInvoker(pShooter, pHouse);
					}
				}
			}
		}
	}
}
