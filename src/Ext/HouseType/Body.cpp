#include "Body.h"

#include <Ext/Side/Body.h>
#include <Utilities/GeneralUtils.h>

HouseTypeExt::ExtContainer HouseTypeExt::ExtMap;

void HouseTypeExt::Initialize() { }

void HouseTypeExt::LoadFromINIFile(CCINIClass* pINI)
{
	auto pThis = this->OwnerObject();
	const char* pSection = pThis->ID;

	if (!pINI->GetSection(pSection))
		return;

	INI_EX exINI(pINI);

	this->EVATag.Read(pINI, pSection, "EVA.Tag");

	this->AttachEffects.LoadFromINI(pINI, pSection);
	this->AttachEffects_AttachOnOwnerChange.Read(exINI, pSection, "AttachEffect.AttachOnOwnerChange");

	this->Crew.Read(exINI, pSection, "Crew");

	this->EliteInfantry.Read(exINI, pSection, "EliteInfantry");
	this->EliteUnits.Read(exINI, pSection, "EliteUnits");
	this->EliteAircraft.Read(exINI, pSection, "EliteAircraft");
	this->EliteBuildings.Read(exINI, pSection, "EliteBuildings");
	this->EliteDefenses.Read(exINI, pSection, "EliteDefenses");
	this->Elite_AffectsAll.Read(exINI, pSection, "Elite.AffectsAll");

	this->Crew.Read<true>(exINI, pSection, "Crew");

	this->RevealHouses.Read<false, true>(exINI, pSection, "RevealHouses");
	this->DisguiseBlinkingVisibility.Read<false, true>(exINI, pSection, "DisguiseBlinkingVisibility");

	this->Academy_AllowCountryFilter.Read(exINI, pSection, "Academy.AllowCountryFilter");
}

template <typename T>
void HouseTypeExt::Serialize(T& Stm)
{
	Stm
		.Process(this->EVATag)
		
		.Process(this->AttachEffects)
		.Process(this->AttachEffects_AttachOnOwnerChange)
		.Process(this->Crew)

		.Process(this->EliteInfantry)
		.Process(this->EliteUnits)
		.Process(this->EliteAircraft)
		.Process(this->EliteBuildings)
		.Process(this->EliteDefenses)
		.Process(this->Elite_AffectsAll)

		.Process(this->VeteranBuildings)
		.Process(this->RevealHouses)
		.Process(this->DisguiseBlinkingVisibility)
		.Process(this->Academy_AllowCountryFilter)
		;
}

void HouseTypeExt::LoadFromStream(PhobosStreamReader& Stm)
{
	AbstractTypeExt::LoadFromStream(Stm);
	this->Serialize(Stm);
}

void HouseTypeExt::SaveToStream(PhobosStreamWriter& Stm)
{
	AbstractTypeExt::SaveToStream(Stm);
	this->Serialize(Stm);
}

bool HouseTypeExt::LoadGlobals(PhobosStreamReader& Stm)
{
	return Stm
		.Success();
}

bool HouseTypeExt::SaveGlobals(PhobosStreamWriter& Stm)
{
	return Stm
		.Success();
}

// =============================
// container

HouseTypeExt::ExtContainer::ExtContainer() : Container("HouseTypeClass") { }
HouseTypeExt::ExtContainer::~ExtContainer() = default;

// =============================
// container hooks

DEFINE_HOOK(0x511635, HouseTypeClass_CTOR_1, 0x5)
{
	GET(HouseTypeClass*, pItem, EAX);

	HouseTypeExt::ExtMap.TryAllocate(pItem);
	return 0;
}

DEFINE_HOOK(0x511643, HouseTypeClass_CTOR_2, 0x5)
{
	GET(HouseTypeClass*, pItem, EAX);

	HouseTypeExt::ExtMap.TryAllocate(pItem);
	return 0;
}

DEFINE_HOOK(0x5127CF, HouseTypeClass_DTOR, 0x6)
{
	GET(HouseTypeClass*, pItem, ESI);

	HouseTypeExt::ExtMap.Remove(pItem);
	return 0;
}

DEFINE_HOOK_AGAIN(0x51215A, HouseTypeClass_LoadFromINI, 0x5)
DEFINE_HOOK(0x51214F, HouseTypeClass_LoadFromINI, 0x5)
{
	GET(HouseTypeClass*, pItem, EBX);
	GET_BASE(CCINIClass*, pINI, 0x8);

	HouseTypeExt::ExtMap.LoadFromINI(pItem, pINI);
	return 0;
}
