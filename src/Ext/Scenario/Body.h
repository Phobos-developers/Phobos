#pragma once

#include "ScenarioLightingState.h"

#include <ScenarioClass.h>

#include <Utilities/Container.h>
#include <Utilities/TemplateDef.h>

#include <Ext/Techno/Body.h>

struct ExtendedVariable
{
	char Name[0x100];
	int Value;
};

class ScenarioExt
{
public:
	using base_type = ScenarioClass;

	static constexpr DWORD Canary = 0xABCD1595;

	class ExtData final : public Extension<ScenarioClass>
	{
	public:

		bool ShowBriefing;
		int BriefingTheme;

		std::map<int, CellStruct> Waypoints;
		std::map<int, ExtendedVariable> Variables[2]; // 0 for local, 1 for global

		std::vector<TechnoExt*> AutoDeathObjects;
		std::vector<TechnoExt*> TransportReloaders; // Objects that can reload ammo in limbo

		bool SWSidebar_Enable;
		std::vector<int> SWSidebar_Indices;

		std::vector<std::wstring> RecordMessages;

		PhobosFixedString<64u> DefaultLS640BkgdName;
		PhobosFixedString<64u> DefaultLS800BkgdName;
		PhobosFixedString<64u> DefaultLS800BkgdPal;

		std::vector<TechnoExt*> LimboLaunchers;

		std::map<int, int> TriggerTypePlayerAtXOwners; // TriggerTypeClass ArrayIndex -> Player slot index

		DynamicVectorClass<FootClass*> UndergroundTracker; // Technos that are underground.
		DynamicVectorClass<TechnoClass*> SpecialTracker; // For special purposes, like tracking technos that are forced moving. Currently unused.
		DynamicVectorClass<TechnoClass*> FallingDownTracker; // Technos that are falling down, parachutes and land technos falling from bridge.

		int EVAIndex;

		int FiringAnimUpdateCount;

		int MissionTimer_Type;
		int MissionTimer_Variable;
		bool MissionTimer_Reverse;

		std::unique_ptr<ScenarioLightingState> PendingLighting;

		ExtData(ScenarioClass* OwnerObject) : Extension<ScenarioClass>(OwnerObject)
			, ShowBriefing { false }
			, BriefingTheme { -1 }
			, Waypoints { }
			, Variables { }
			, AutoDeathObjects {}
			, TransportReloaders {}
			, SWSidebar_Enable { true }
			, SWSidebar_Indices {}
			, RecordMessages {}
			, DefaultLS640BkgdName {}
			, DefaultLS800BkgdName {}
			, DefaultLS800BkgdPal {}
			, LimboLaunchers {}
			, TriggerTypePlayerAtXOwners {}
			, UndergroundTracker {}
			, SpecialTracker {}
			, FallingDownTracker {}
			, EVAIndex { -2 }
			, FiringAnimUpdateCount { 0 }
			, MissionTimer_Type { 0 }
			, MissionTimer_Variable { 0 }
			, MissionTimer_Reverse { false }
		{ }

		static void SetVariableToByID(bool bIsGlobal, int nIndex, char bState);
		static void GetVariableStateByID(bool bIsGlobal, int nIndex, char* pOut);
		static void ReadVariables(bool bIsGlobal, CCINIClass* pINI);
		static void SaveVariablesToFile(bool isGlobal);

		virtual ~ExtData() = default;

		virtual void LoadFromINIFile(CCINIClass* pINI) override;

		virtual void LoadFromStream(PhobosStreamReader& Stm) override;
		virtual void SaveToStream(PhobosStreamWriter& Stm) override;

		void UpdateAutoDeathObjectsInLimbo();
		void UpdateTransportReloaders();
		void RegisterAutoDeath(TechnoClass* pTechno);
	private:
		template <typename T>
		void Serialize(T& Stm);
	};

private:
	static std::unique_ptr<ExtData> Data;

public:
	static IStream* g_pStm;

	static bool CellParsed;

	static void Allocate(ScenarioClass* pThis);
	static void Remove(ScenarioClass* pThis);

	static void LoadFromINIFile(ScenarioClass* pThis, CCINIClass* pINI);

	static void ClearScenarioTypeLists();

	static ExtData* Global()
	{
		return Data.get();
	}

	static void Clear()
	{
		Allocate(ScenarioClass::Instance);
		CellParsed = false;
	}
};
