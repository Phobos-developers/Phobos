#include "SkillValidate.h"
#include "SkillValidateCore.h"

#include <BuildingTypeClass.h>
#include <TechnoTypeClass.h>

#include <Ext/Skill/SkillAdapter.h>
#include <Utilities/Debug.h>
#include <Utilities/GeneralUtils.h>

namespace SkillValidate
{
	namespace
	{
		using namespace SkillValidateCore;

		std::string TrimmedSection(const std::string& raw)
		{
			std::string s = raw;
			trim(s);
			return s;
		}

		// Read-only adapter directly over INIFileBuffer / INIBufferReader and engine
		// TechnoType/BuildingType tables. Never allocates TechnoTypeExt::TypeData and
		// never registers entries in CommandSetRegistry or SkillTypeRegistry (so
		// CommandButtonData::RegistrationOrder and lazy loading remain untouched).
		struct ReadOnlyIniRuleSource
		{
			bool HasSection(const std::string& rawName) const
			{
				const std::string section = TrimmedSection(rawName);
				return !section.empty()
					&& (INI::HasSection(INI::Rules, section.c_str())
						|| INI::GetSection(INI::Rules, section.c_str()) != nullptr);
			}

			bool HasTechnoType(const std::string& rawId) const
			{
				const std::string id = TrimmedSection(rawId);
				return !id.empty() && TechnoTypeClass::Find(id.c_str()) != nullptr;
			}

			bool HasBuildingType(const std::string& rawId) const
			{
				const std::string id = TrimmedSection(rawId);
				return !id.empty() && BuildingTypeClass::Find(id.c_str()) != nullptr;
			}

			bool ReadSkillView(const std::string& rawName, SkillSectionView& out) const
			{
				const std::string section = TrimmedSection(rawName);
				INIBufferReader* reader = section.empty()
					? nullptr : INI::GetSection(INI::Rules, section.c_str());
				if (!reader)
				{
					return false;
				}
				std::string probe;
				if (!reader->TryGet<std::string>("Skill.Name", probe)
					&& !reader->TryGet<std::string>("Skill.Cast.AttachEffects", probe)
					&& !reader->TryGet<std::string>("Skill.Cast.Weapon", probe)
					&& !reader->TryGet<std::string>("Skill.Cast.Weapons", probe)
					&& !reader->TryGet<std::string>("Skill.Type", probe))
				{
					return false;
				}

				out = {};
				out.ID = section;
				out.NextSkill = TrimmedSection(reader->Get<std::string>("Skill.Next", ""));
				out.LegacyCastSpawnType = TrimmedSection(reader->Get<std::string>("Skill.Cast.SpawnType", ""));
				out.ProductionBuildingType = TrimmedSection(reader->Get<std::string>("Skill.Production.BuildingType", ""));
				out.FactoryUnitType = TrimmedSection(reader->Get<std::string>("Skill.Factory.UnitType", ""));

				auto readStage = [&](const char* stageName, StageSectionView& stageOut)
				{
					const std::string prefix = std::string("Skill.") + stageName + ".";
					stageOut.CommandLinkSkill = TrimmedSection(
						reader->Get<std::string>((prefix + "CommandLink.Skill").c_str(), ""));
					stageOut.SpawnTypes = reader->GetList<std::string>(prefix + "SpawnTypes", {});
				};
				readStage("Windup", out.Windup);
				readStage("Channel", out.Channel);
				readStage("Cast", out.Cast);
				return true;
			}

			bool ReadCommandSetView(const std::string& rawName, CommandSetSectionView& out) const
			{
				const std::string section = TrimmedSection(rawName);
				INIBufferReader* reader = section.empty()
					? nullptr : INI::GetSection(INI::Rules, section.c_str());
				INILinkedBuffer* linked = reader ? reader->GetLinkedBuffer() : nullptr;
				if (!linked)
				{
					return false;
				}
				std::string probe;
				if (!linked->GetUnparsed("UI.Buttons", probe)
					&& !linked->GetUnparsed("UI.Slot1", probe)
					&& !linked->GetUnparsed("UI.Layout", probe)
					&& !linked->GetUnparsed("UI.Collect", probe)
					&& !linked->GetUnparsed("UI.CollectTags", probe)
					&& !linked->GetUnparsed("UI.ShowPassenger", probe)
					&& !linked->GetUnparsed("UI.ShowPassengers", probe)
					&& !linked->GetUnparsed("UI.OverrideOriginal", probe)
					&& !linked->GetUnparsed("UI.RevealToAll", probe))
				{
					return false;
				}

				out = {};
				out.ID = section;
				out.Buttons = reader->GetList<std::string>("UI.Buttons", {});
				for (int slot = 1; slot <= 32; ++slot)
				{
					const std::string key = "UI.Slot" + std::to_string(slot);
					std::string slotList = reader->Get<std::string>(key.c_str(), "");
					if (!slotList.empty())
					{
						std::vector<std::string> ids{};
						split(slotList, ",", &ids);
						for (std::string& id : ids)
						{
							trim(id);
							if (!id.empty())
							{
								out.SlotButtons.push_back(std::move(id));
							}
						}
					}
				}
				return true;
			}

			bool ReadCommandButtonView(const std::string& rawName, CommandButtonSectionView& out) const
			{
				const std::string section = TrimmedSection(rawName);
				INIBufferReader* reader = section.empty()
					? nullptr : INI::GetSection(INI::Rules, section.c_str());
				if (!reader)
				{
					return false;
				}
				std::string probe;
				if (!reader->TryGet<std::string>("UI.Action", probe)
					&& !reader->TryGet<std::string>("UI.Skill", probe)
					&& !reader->TryGet<std::string>("UI.Icon", probe)
					&& !reader->TryGet<std::string>("UI.IconPCX", probe)
					&& !reader->TryGet<std::string>("UI.UIName", probe)
					&& !reader->TryGet<std::string>("UI.Text", probe)
					&& !reader->TryGet<std::string>("UI.Info", probe)
					&& !reader->TryGet<std::string>("UI.Info.Counter.Watch", probe)
					&& !reader->TryGet<std::string>("UI.Info.Stack.Watch", probe)
					&& !reader->TryGet<std::string>("UI.Info.Duration.Watch", probe)
					&& !reader->TryGet<std::string>("UI.Info.InitDelay.Watch", probe))
				{
					return false;
				}

				out = {};
				out.ID = section;
				const std::string action = uppercase(reader->Get<std::string>("UI.Action", "CastSkill"));
				if (action == "CASTSKILL" || action == "CAST" || action.empty())
				{
					out.Action = ButtonActionKind::CastSkill;
				}
				else if (action == "OPENSET" || action == "OPEN")
				{
					out.Action = ButtonActionKind::OpenSet;
				}
				else
				{
					out.Action = ButtonActionKind::Other;
				}
				out.Skill = TrimmedSection(reader->Get<std::string>("UI.Skill", ""));
				out.CommandSet = TrimmedSection(reader->Get<std::string>("UI.CommandSet", ""));
				return true;
			}

			template <typename Fn>
			void ForEachTechnoSection(Fn&& fn) const
			{
				for (int i = 0; i < TechnoTypeClass::Array.Count; ++i)
				{
					const TechnoTypeClass* type = TechnoTypeClass::Array.Items[i];
					if (!type || !type->ID[0])
					{
						continue;
					}
					INIBufferReader* reader = INI::GetSection(INI::Rules, type->ID);
					INILinkedBuffer* linked = reader ? reader->GetLinkedBuffer() : nullptr;
					if (!linked)
					{
						continue;
					}
					std::string probe;
					const bool hasAnySkillKey =
						linked->GetUnparsed("Skills", probe)
						|| linked->GetUnparsed("Occupy.Skills", probe)
						|| linked->GetUnparsed("Occupy.EliteSkills", probe)
						|| linked->GetUnparsed("Passenger.Skills", probe)
						|| linked->GetUnparsed("Passenger.EliteSkills", probe)
						|| linked->GetUnparsed("UI.CommandSets", probe);
					if (!hasAnySkillKey)
					{
						continue;
					}

					TechnoRefsView refs{};
					refs.ID = type->ID;
					refs.Skills = reader->GetList<std::string>("Skills", {});
					refs.OccupySkills = reader->GetList<std::string>("Occupy.Skills", {});
					refs.OccupyEliteSkills = reader->GetList<std::string>("Occupy.EliteSkills", {});
					refs.PassengerSkills = reader->GetList<std::string>("Passenger.Skills", {});
					refs.PassengerEliteSkills = reader->GetList<std::string>("Passenger.EliteSkills", {});
					refs.CommandSets = reader->GetList<std::string>("UI.CommandSets", {});
					fn(refs);
				}
			}
		};

		void LogIssue(const ValidationIssue& issue)
		{
			switch (issue.Kind)
			{
			case IssueKind::MissingSkillSection:
				Debug::Log("[SkillValidate] %s [%s] references missing Skill section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::InvalidSkillSection:
				Debug::Log("[SkillValidate] %s [%s] references non-Skill section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::MissingCommandSetSection:
				Debug::Log("[SkillValidate] %s [%s] references missing CommandSet section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::InvalidCommandSetSection:
				Debug::Log("[SkillValidate] %s [%s] references non-CommandSet section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::MissingCommandButtonSection:
				Debug::Log("[SkillValidate] %s [%s] references missing CommandButton section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::InvalidCommandButtonSection:
				Debug::Log("[SkillValidate] %s [%s] references non-CommandButton section [%s]\n",
					issue.ReferrerKind.c_str(), issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::EmptyButtonSkill:
				Debug::Log("[SkillValidate] CommandButton [%s] Action=CastSkill has empty UI.Skill=\n",
					issue.ReferrerId.c_str());
				break;
			case IssueKind::EmptyButtonCommandSet:
				Debug::Log("[SkillValidate] CommandButton [%s] Action=OpenSet has empty UI.CommandSet=\n",
					issue.ReferrerId.c_str());
				break;
			case IssueKind::MissingSpawnTechnoType:
				Debug::Log("[SkillValidate] Skill [%s] %s=[%s] TechnoType not found\n",
					issue.ReferrerId.c_str(), issue.ReferrerKind.c_str(), issue.Target.c_str());
				break;
			case IssueKind::MissingProductionBuildingType:
				Debug::Log("[SkillValidate] Skill [%s] Production.BuildingType=[%s] BuildingType not found\n",
					issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			case IssueKind::MissingFactoryUnitType:
				Debug::Log("[SkillValidate] Skill [%s] Factory.UnitType=[%s] TechnoType not found\n",
					issue.ReferrerId.c_str(), issue.Target.c_str());
				break;
			}
		}
	}

	int ValidateLoadedRules(const std::vector<std::string>& defaultPassengerSets)
	{
		const ReadOnlyIniRuleSource source{};
		const int warnings = ValidateRuleGraph(source, defaultPassengerSets,
			[](const ValidationIssue& issue)
			{
				LogIssue(issue);
			});
		if (warnings > 0)
		{
			Debug::Log("[SkillValidate] completed with %d configuration warning(s)\n", warnings);
		}
		return warnings;
	}
}
