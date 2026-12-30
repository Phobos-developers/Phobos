#pragma once

class HouseClass;
class InfantryClass;
class TechnoClass;

namespace SkillApi
{
	void OnLateLogicUpdate();

	void OnHealthChanged(TechnoClass* unit, int oldValue, int newValue);
	void OnAmmoChanged(TechnoClass* unit, int oldValue, int newValue);
	void OnMoneyChanged(HouseClass* house, int oldValue, int newValue);

	void SyncContainerMembers(TechnoClass* container);
	void OnMemberVeterancyChanged(TechnoClass* member);

	int TryGetSHPBodyFrame(TechnoClass* unit);
	int TryGetInfantryActionFrame(InfantryClass* infantry);
}
