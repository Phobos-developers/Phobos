#include "AresFunctions.h"
#include "AresHelper.h"
#include "Patch.h"

#define NOTE_ARES_FUN(name,reladdr) AresFunctions::name = reinterpret_cast<decltype(AresFunctions::name)>(AresHelper::AresBaseAddress + reladdr)

decltype(AresFunctions::ConvertTypeTo) AresFunctions::ConvertTypeTo = nullptr;
decltype(AresFunctions::CreateAresEBolt) AresFunctions::CreateAresEBolt = nullptr;
decltype(AresFunctions::SpawnSurvivors) AresFunctions::SpawnSurvivors = nullptr;
decltype(AresFunctions::IsTargetConstraintsEligible) AresFunctions::IsTargetConstraintsEligible = nullptr;
decltype(AresFunctions::UnitDeliveryStateMachine_Update) AresFunctions::UnitDeliveryStateMachine_Update = nullptr;
decltype(AresFunctions::SetSpotlight) AresFunctions::SetSpotlight = nullptr;
decltype(AresFunctions::ApplyAbductor) AresFunctions::ApplyAbductor = nullptr;
decltype(AresFunctions::ApplyPermaMC) AresFunctions::ApplyPermaMC = nullptr;
decltype(AresFunctions::DetailsCurrentlyEnabled) AresFunctions::DetailsCurrentlyEnabled = nullptr;
decltype(AresFunctions::SendPDPlane) AresFunctions::SendPDPlane = nullptr;
decltype(AresFunctions::PickSuperWeaponTarget) AresFunctions::PickSuperWeaponTarget = nullptr;
std::function<AresSWTypeExtData* (SuperWeaponTypeClass*)> AresFunctions::SWTypeExtMap_Find;
PhobosMap<ObjectClass*, AlphaShapeClass*>* AresFunctions::AlphaExtMap = nullptr;
PhobosMap<BombClass*, WeaponTypeClass**>* AresFunctions::BombExtMap = nullptr;

decltype(AresFunctions::Infiltrate) AresFunctions::Infiltrate = nullptr;

decltype(AresFunctions::GetTunnel) AresFunctions::GetTunnel = nullptr;
decltype(AresFunctions::AddPassengerFromTunnel) AresFunctions::AddPassengerFromTunnel = nullptr;

decltype(AresFunctions::ReverseEngineer) AresFunctions::ReverseEngineer = nullptr;
decltype(AresFunctions::GetCrew) AresFunctions::GetCrew = nullptr;

decltype(AresFunctions::FindEVAIndex) AresFunctions::FindEVAIndex = nullptr;

void* AresFunctions::_SWTypeExtMap = nullptr;
decltype(AresFunctions::_SWTypeExtMapFind) AresFunctions::_SWTypeExtMapFind = nullptr;

void Apply_Ares3_0_Patches();
void Apply_Ares3_0p1_Patches();

void AresFunctions::InitAres3_0()
{
	NOTE_ARES_FUN(ConvertTypeTo, 0x43650);

	NOTE_ARES_FUN(CreateAresEBolt, 0x550F0);

	// an issue occured with this fix enabled: sometimes survivor will be spawned at coordinate 0,0
	if constexpr (AresFunctions::AresWasWrongAboutSpawnSurvivors)
	{
		Patch::Apply_RAW(AresHelper::AresBaseAddress + 0x4C0EB, { 0x5C });
		Patch::Apply_RAW(AresHelper::AresBaseAddress + 0x48C69, { 0x30 });
	}
	else
	{
		NOTE_ARES_FUN(SpawnSurvivors, 0x464C0);
	}

	NOTE_ARES_FUN(IsTargetConstraintsEligible, 0x032110);

	NOTE_ARES_FUN(UnitDeliveryStateMachine_Update, 0x075DE0);

	NOTE_ARES_FUN(SetSpotlight, 0x046420);

	NOTE_ARES_FUN(ApplyAbductor, 0x054A80);
	
	NOTE_ARES_FUN(ApplyPermaMC, 0x052CD0);

	NOTE_ARES_FUN(DetailsCurrentlyEnabled, 0x02A6C0);

	NOTE_ARES_FUN(SendPDPlane, 0x0741A0);

	NOTE_ARES_FUN(PickSuperWeaponTarget, 0x038640);

	NOTE_ARES_FUN(_SWTypeExtMapFind, 0x57C70);
	NOTE_ARES_FUN(_SWTypeExtMap, 0xC1C54);
	SWTypeExtMap_Find = [](SuperWeaponTypeClass* swt) { return _SWTypeExtMapFind(_SWTypeExtMap, swt); };

	NOTE_ARES_FUN(AlphaExtMap, 0xC1924);
	NOTE_ARES_FUN(BombExtMap, 0xC1DE0);

	// BuildingExt
	NOTE_ARES_FUN(AresFunctions::Infiltrate, 0x12000);

	// BuildingTypeExt
	NOTE_ARES_FUN(AresFunctions::GetTunnel, 0x0D740);
	NOTE_ARES_FUN(AresFunctions::AddPassengerFromTunnel, 0x09000);

	// HouseExt
	NOTE_ARES_FUN(ReverseEngineer, 0x022360);
	NOTE_ARES_FUN(GetCrew, 0x021230);

	// VoxClass
	NOTE_ARES_FUN(AresFunctions::FindEVAIndex, 0x063560);

#ifndef USING_MULTIFINITE_SYRINGE
	Apply_Ares3_0_Patches();
#endif
}

void AresFunctions::InitAres3_0p1()
{
	NOTE_ARES_FUN(ConvertTypeTo, 0x44130);

	NOTE_ARES_FUN(CreateAresEBolt, 0x55DA0);

	// an issue occured with this fix enabled: sometimes survivor will be spawned at coordinate 0,0
	if constexpr (AresFunctions::AresWasWrongAboutSpawnSurvivors)
	{
		Patch::Apply_RAW(AresHelper::AresBaseAddress + 0x4CD4B, { 0x5C });
		Patch::Apply_RAW(AresHelper::AresBaseAddress + 0x498B9, { 0x30 });
	}
	else
	{
		NOTE_ARES_FUN(SpawnSurvivors, 0x47030);
	}

	NOTE_ARES_FUN(IsTargetConstraintsEligible, 0x032AF0);

	NOTE_ARES_FUN(UnitDeliveryStateMachine_Update, 0x076E90);

	NOTE_ARES_FUN(SetSpotlight, 0x046F90);

	NOTE_ARES_FUN(ApplyAbductor, 0x055730);

	NOTE_ARES_FUN(ApplyPermaMC, 0x053980);

	NOTE_ARES_FUN(DetailsCurrentlyEnabled, 0x02B1C0);

	NOTE_ARES_FUN(SendPDPlane, 0x075250);

	NOTE_ARES_FUN(PickSuperWeaponTarget, 0x0390E0);

	NOTE_ARES_FUN(_SWTypeExtMapFind, 0x58900);
	NOTE_ARES_FUN(_SWTypeExtMap, 0xC2C50);
	SWTypeExtMap_Find = [](SuperWeaponTypeClass* swt) { return _SWTypeExtMapFind(_SWTypeExtMap, swt); };

	NOTE_ARES_FUN(AlphaExtMap, 0xC2988);
	NOTE_ARES_FUN(BombExtMap, 0xC2DFC);

	// BuildingExt
	NOTE_ARES_FUN(AresFunctions::Infiltrate, 0x12590);

	// BuildingTypeExt
	NOTE_ARES_FUN(AresFunctions::GetTunnel, 0x0DA30);
	NOTE_ARES_FUN(AresFunctions::AddPassengerFromTunnel, 0x09040);

	// HouseExt
	NOTE_ARES_FUN(ReverseEngineer, 0x022DE0);
	NOTE_ARES_FUN(GetCrew, 0x021CB0);

	// VoxClass
	NOTE_ARES_FUN(AresFunctions::FindEVAIndex, 0x0642B0);

#ifndef USING_MULTIFINITE_SYRINGE
	Apply_Ares3_0p1_Patches();
#endif
}

#undef NOTE_ARES_FUN

void AresFunctions::InitNoAres()
{
	Patch::Apply_RAW(0x6CDE40, { 0xC2, 0x08, 0x00, 0x90, 0x67 });
}
