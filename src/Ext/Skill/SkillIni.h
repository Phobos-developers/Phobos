#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <CCINIClass.h>
#include <GeneralDefinitions.h>
#include <GeneralStructures.h>
#include <MissionClass.h>

namespace SkillStr
{
	inline void TrimInPlace(std::string& s)
	{
		size_t b = 0;
		while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n'))
		{
			++b;
		}
		size_t e = s.size();
		while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n'))
		{
			--e;
		}
		if (b > 0 || e < s.size())
		{
			s = s.substr(b, e - b);
		}
	}

	inline std::string TrimCopy(std::string s)
	{
		TrimInPlace(s);
		return s;
	}

	inline std::string Upper(std::string s)
	{
		for (char& c : s)
		{
			c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		}
		return s;
	}

	inline std::string Lower(std::string s)
	{
		for (char& c : s)
		{
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return s;
	}

	inline void Split(const std::string& text, char delim, std::vector<std::string>& out, bool trimTokens = true)
	{
		out.clear();
		size_t pos = 0;
		while (pos <= text.size())
		{
			const size_t comma = text.find(delim, pos);
			std::string token = (comma == std::string::npos)
				? text.substr(pos)
				: text.substr(pos, comma - pos);
			if (trimTokens)
			{
				TrimInPlace(token);
			}
			if (!token.empty())
			{
				out.push_back(std::move(token));
			}
			if (comma == std::string::npos)
			{
				break;
			}
			pos = comma + 1;
		}
	}

	inline bool IsNone(const std::string& s)
	{
		std::string t = TrimCopy(s);
		return t.empty() || _stricmp(t.c_str(), "none") == 0 || _stricmp(t.c_str(), "<none>") == 0;
	}

	inline bool IsNotNone(const std::string& s)
	{
		return !IsNone(s);
	}

	inline void ClearIfGetNone(std::vector<std::string>& list)
	{
		if (list.size() == 1 && IsNone(list[0]))
		{
			list.clear();
		}
	}

	inline std::string EnsureExtension(const std::string& raw, const char* extWithDot)
	{
		std::string s = TrimCopy(raw);
		if (IsNone(s))
		{
			return {};
		}
		if (s.find('.') == std::string::npos && extWithDot && *extWithDot)
		{
			s += extWithDot;
		}
		return s;
	}

	inline bool TryParseBool(const std::string& raw, bool& out)
	{
		const std::string s = Upper(TrimCopy(raw));
		if (s.empty())
		{
			return false;
		}
		const char c = s[0];
		if (c == '1' || c == 'T' || c == 'Y')
		{
			out = true;
			return true;
		}
		if (c == '0' || c == 'F' || c == 'N')
		{
			out = false;
			return true;
		}
		return false;
	}

	inline bool TryParseMission(const std::string& raw, Mission& out)
	{
		const std::string s = TrimCopy(raw);
		if (s.empty())
		{
			return false;
		}
		if (IsNone(s))
		{
			out = Mission::None;
			return true;
		}
		const Mission m = MissionControlClass::FindIndex(s.c_str());
		if (m != Mission::None)
		{
			out = m;
			return true;
		}
		return false;
	}
}

namespace SkillIni
{
	struct OverlaySection
	{
		std::string Name{};
		std::vector<std::pair<std::string, std::string>> Entries{};
	};

	namespace detail
	{
		inline std::unordered_map<std::string, OverlaySection>& OverlaySections()
		{
			static std::unordered_map<std::string, OverlaySection> s_map{};
			return s_map;
		}

		inline std::vector<std::string>& OverlaySectionOrder()
		{
			static std::vector<std::string> s_order{};
			return s_order;
		}

		inline bool IsSkippedMapGeometrySection(const char* name) noexcept
		{
			static constexpr const char* kSkip[] = {
				"IsoMapPack5", "OverlayPack", "OverlayDataPack", "Preview", "PreviewPack",
				"Terrain", "Waypoints", "Infantry", "Units", "Structures", "Aircraft",
				"CellTags", "Smudge", "Digest", "Header", "VariableNames", "Triggers",
				"Events", "Actions", "Tags"
			};
			for (const char* s : kSkip)
			{
				if (_stricmp(name, s) == 0)
				{
					return true;
				}
			}
			return false;
		}

		inline const OverlaySection* FindOverlay(const std::string& trimmedSection)
		{
			if (trimmedSection.empty())
			{
				return nullptr;
			}
			auto& map = OverlaySections();
			if (map.empty())
			{
				return nullptr;
			}
			auto it = map.find(SkillStr::Upper(trimmedSection));
			return it != map.end() ? &it->second : nullptr;
		}

		inline std::string CleanRawValue(std::string val)
		{
			const size_t commentPos = val.find(';');
			if (commentPos != std::string::npos)
			{
				val.erase(commentPos);
			}
			SkillStr::TrimInPlace(val);
			return val;
		}
	}

	inline CCINIClass* Rules() noexcept
	{
		return CCINIClass::INI_Rules;
	}

	inline CCINIClass* Art() noexcept
	{
		return &CCINIClass::INI_Art;
	}

	// Ares.dll caches INIClass::CurrentSectionName ([pINI + 4]) by raw pointer equality
	// (cmp [ebp+4], edi) without strcmp(). Any transient stack SSO or recycled heap
	// std::string buffer passed to INIClass methods MUST NOT remain cached in pINI.
	inline void InvalidateSectionCache(INIClass* pINI) noexcept
	{
		if (pINI)
		{
			pINI->CurrentSectionName = nullptr;
			pINI->CurrentSection = nullptr;
		}
	}

	inline void ClearAdditions()
	{
		detail::OverlaySections().clear();
		detail::OverlaySectionOrder().clear();
	}

	inline void RecordAddition(CCINIClass* pINI)
	{
		if (!pINI || pINI == CCINIClass::INI_Rules)
		{
			return;
		}
		auto& map = detail::OverlaySections();
		auto& order = detail::OverlaySectionOrder();
		for (auto* sec = pINI->Sections.First(); sec && sec->IsValid(); sec = sec->Next())
		{
			if (!sec->Name || !*sec->Name || detail::IsSkippedMapGeometrySection(sec->Name))
			{
				continue;
			}
			InvalidateSectionCache(pINI);
			const std::string secTrimmed = SkillStr::TrimCopy(sec->Name);
			if (secTrimmed.empty())
			{
				continue;
			}
			const std::string secKey = SkillStr::Upper(secTrimmed);
			auto [it, inserted] = map.try_emplace(secKey);
			if (inserted)
			{
				it->second.Name = secTrimmed;
				order.push_back(secKey);
			}
			OverlaySection& dst = it->second;
			const int keyCount = pINI->GetKeyCount(sec->Name);
			char buf[8192]{};
			for (int i = 0; i < keyCount; ++i)
			{
				const char* rawKey = pINI->GetKeyName(sec->Name, i);
				if (!rawKey || !*rawKey)
				{
					continue;
				}
				std::string k = SkillStr::TrimCopy(rawKey);
				if (k.empty())
				{
					continue;
				}
				const int len = pINI->ReadString(sec->Name, rawKey, "", buf, sizeof(buf));
				std::string v = len > 0 ? detail::CleanRawValue(std::string(buf, static_cast<size_t>(len))) : std::string{};
				bool updated = false;
				for (auto& kv : dst.Entries)
				{
					if (_stricmp(kv.first.c_str(), k.c_str()) == 0)
					{
						kv.second = std::move(v);
						updated = true;
						break;
					}
				}
				if (!updated)
				{
					dst.Entries.emplace_back(std::move(k), std::move(v));
				}
			}
		}
		InvalidateSectionCache(pINI);
	}

	inline bool HasSection(CCINIClass* pINI, const char* section)
	{
		if (!section || !*section)
		{
			return false;
		}
		if (pINI)
		{
			InvalidateSectionCache(pINI);
			const bool found = (pINI->GetSection(section) != nullptr);
			InvalidateSectionCache(pINI);
			if (found)
			{
				return true;
			}
		}
		if (pINI == CCINIClass::INI_Rules)
		{
			return detail::FindOverlay(SkillStr::TrimCopy(section)) != nullptr;
		}
		return false;
	}

	class SectionReader
	{
	public:
		SectionReader() = default;

		SectionReader(CCINIClass* pINI, const char* section)
			: _ini(pINI)
			, _section(section ? SkillStr::TrimCopy(section) : std::string{})
		{
			InvalidateSectionCache(_ini);
			_secPtr = (_ini && !_section.empty()) ? _ini->GetSection(_section.c_str()) : nullptr;
			InvalidateSectionCache(_ini);
			_overlay = (_ini == CCINIClass::INI_Rules && !_section.empty()) ? detail::FindOverlay(_section) : nullptr;
		}

		SectionReader(CCINIClass* pINI, const std::string& section)
			: SectionReader(pINI, section.c_str())
		{ }

		SectionReader(const SectionReader& other)
			: _ini(other._ini)
			, _section(other._section)
			, _secPtr(other._secPtr)
			, _overlay(other._overlay)
		{
			InvalidateSectionCache(_ini);
		}

		SectionReader(SectionReader&& other) noexcept
			: _ini(other._ini)
			, _section{}
			, _secPtr(other._secPtr)
			, _overlay(other._overlay)
		{
			InvalidateSectionCache(other._ini);
			_section = std::move(other._section);
			InvalidateSectionCache(_ini);
			other._ini = nullptr;
			other._secPtr = nullptr;
			other._overlay = nullptr;
		}

		SectionReader& operator=(const SectionReader& other)
		{
			if (this != &other)
			{
				InvalidateSectionCache(_ini);
				InvalidateSectionCache(other._ini);
				_ini = other._ini;
				_section = other._section;
				_secPtr = other._secPtr;
				_overlay = other._overlay;
				InvalidateSectionCache(_ini);
			}
			return *this;
		}

		SectionReader& operator=(SectionReader&& other) noexcept
		{
			if (this != &other)
			{
				InvalidateSectionCache(_ini);
				InvalidateSectionCache(other._ini);
				_ini = other._ini;
				_section = std::move(other._section);
				_secPtr = other._secPtr;
				_overlay = other._overlay;
				InvalidateSectionCache(_ini);
				other._ini = nullptr;
				other._secPtr = nullptr;
				other._overlay = nullptr;
			}
			return *this;
		}

		~SectionReader()
		{
			InvalidateSectionCache(_ini);
		}

		bool Valid() const noexcept
		{
			return (_ini != nullptr && _secPtr != nullptr) || _overlay != nullptr;
		}

		const std::string& SectionName() const noexcept
		{
			return _section;
		}

		bool HasKey(const char* key) const
		{
			if (!Valid() || !key || !*key)
			{
				return false;
			}
			if (_overlay)
			{
				for (const auto& kv : _overlay->Entries)
				{
					if (_stricmp(kv.first.c_str(), key) == 0)
					{
						return true;
					}
				}
			}
			if (!_ini || !_secPtr)
			{
				return false;
			}
			const char* secName = (_secPtr->Name && *_secPtr->Name) ? _secPtr->Name : _section.c_str();
			char buf[4096]{};
			return _ini->ReadString(secName, key, "", buf, sizeof(buf)) > 0
				|| _ini->Exists(secName, key);
		}

		bool HasKey(const std::string& key) const
		{
			return HasKey(key.c_str());
		}

		bool ReadRaw(const char* key, std::string& out) const
		{
			if (!Valid() || !key || !*key)
			{
				return false;
			}
			if (_overlay)
			{
				for (const auto& kv : _overlay->Entries)
				{
					if (_stricmp(kv.first.c_str(), key) == 0)
					{
						out = kv.second;
						return !out.empty();
					}
				}
			}
			if (!_ini || !_secPtr)
			{
				return false;
			}
			const char* secName = (_secPtr->Name && *_secPtr->Name) ? _secPtr->Name : _section.c_str();
			char buf[8192]{};
			const int len = _ini->ReadString(secName, key, "", buf, sizeof(buf));
			if (len <= 0)
			{
				return false;
			}
			out.assign(buf, static_cast<size_t>(len));
			// Strip inline ';' comment if any remained and trim whitespace
			const size_t commentPos = out.find(';');
			if (commentPos != std::string::npos)
			{
				out.erase(commentPos);
			}
			SkillStr::TrimInPlace(out);
			return !out.empty();
		}

		bool TryGet(const char* key, std::string& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			out = SkillStr::IsNone(raw) ? std::string{} : std::move(raw);
			return true;
		}

		bool TryGet(const std::string& key, std::string& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGetRawNonEmpty(const char* key) const
		{
			std::string raw{};
			return ReadRaw(key, raw);
		}

		bool TryGet(const char* key, int& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			char* endPtr = nullptr;
			const long val = std::strtol(raw.c_str(), &endPtr, 10);
			if (endPtr == raw.c_str())
			{
				return false;
			}
			out = static_cast<int>(val);
			return true;
		}

		bool TryGet(const std::string& key, int& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, double& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			const bool isPct = !raw.empty() && raw.back() == '%';
			char* endPtr = nullptr;
			const double val = std::strtod(raw.c_str(), &endPtr);
			if (endPtr == raw.c_str())
			{
				return false;
			}
			out = isPct ? (val * 0.01) : val;
			return true;
		}

		bool TryGet(const std::string& key, double& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, float& out) const
		{
			double d = 0.0;
			if (!TryGet(key, d))
			{
				return false;
			}
			out = static_cast<float>(d);
			return true;
		}

		bool TryGet(const std::string& key, float& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, bool& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			return SkillStr::TryParseBool(raw, out);
		}

		bool TryGet(const std::string& key, bool& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, CoordStruct& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			std::vector<std::string> parts{};
			SkillStr::Split(raw, ',', parts);
			if (parts.size() < 3)
			{
				return false;
			}
			out.X = std::atoi(parts[0].c_str());
			out.Y = std::atoi(parts[1].c_str());
			out.Z = std::atoi(parts[2].c_str());
			return true;
		}

		bool TryGet(const std::string& key, CoordStruct& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, Point2D& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			std::vector<std::string> parts{};
			SkillStr::Split(raw, ',', parts);
			if (parts.size() < 2)
			{
				return false;
			}
			out.X = std::atoi(parts[0].c_str());
			out.Y = std::atoi(parts[1].c_str());
			return true;
		}

		bool TryGet(const std::string& key, Point2D& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, ColorStruct& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			std::vector<std::string> parts{};
			SkillStr::Split(raw, ',', parts);
			if (parts.size() < 3)
			{
				return false;
			}
			out.R = static_cast<BYTE>(std::clamp(std::atoi(parts[0].c_str()), 0, 255));
			out.G = static_cast<BYTE>(std::clamp(std::atoi(parts[1].c_str()), 0, 255));
			out.B = static_cast<BYTE>(std::clamp(std::atoi(parts[2].c_str()), 0, 255));
			return true;
		}

		bool TryGet(const std::string& key, ColorStruct& out) const
		{
			return TryGet(key.c_str(), out);
		}

		bool TryGet(const char* key, Mission& out) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return false;
			}
			return SkillStr::TryParseMission(raw, out);
		}

		bool TryGet(const std::string& key, Mission& out) const
		{
			return TryGet(key.c_str(), out);
		}

		std::string GetString(const char* key, const char* def = "") const
		{
			std::string val{};
			if (TryGet(key, val))
			{
				return val;
			}
			return def ? std::string(def) : std::string{};
		}

		std::string GetString(const std::string& key, const char* def = "") const
		{
			return GetString(key.c_str(), def);
		}

		template <typename T>
		T Get(const char* key, T def) const
		{
			T val = def;
			if (TryGet(key, val))
			{
				return val;
			}
			return def;
		}

		template <typename T>
		T Get(const std::string& key, T def) const
		{
			return Get<T>(key.c_str(), def);
		}

		Point2D GetRange(const char* key, Point2D def) const
		{
			return Get<Point2D>(key, def);
		}

		std::vector<std::string> GetStringList(const char* key, const std::vector<std::string>& def = {}) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return def;
			}
			if (SkillStr::IsNone(raw))
			{
				return {};
			}
			std::vector<std::string> out{};
			SkillStr::Split(raw, ',', out);
			SkillStr::ClearIfGetNone(out);
			return out;
		}

		std::vector<std::string> GetStringList(const std::string& key, const std::vector<std::string>& def = {}) const
		{
			return GetStringList(key.c_str(), def);
		}

		std::vector<int> GetIntList(const char* key, const std::vector<int>& def = {}) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return def;
			}
			if (SkillStr::IsNone(raw))
			{
				return {};
			}
			std::vector<std::string> parts{};
			SkillStr::Split(raw, ',', parts);
			std::vector<int> out{};
			out.reserve(parts.size());
			for (const std::string& p : parts)
			{
				out.push_back(std::atoi(p.c_str()));
			}
			return out;
		}

		std::vector<int> GetIntList(const std::string& key, const std::vector<int>& def = {}) const
		{
			return GetIntList(key.c_str(), def);
		}

		std::vector<Mission> GetMissionList(const char* key, const std::vector<Mission>& def = {}) const
		{
			std::string raw{};
			if (!ReadRaw(key, raw))
			{
				return def;
			}
			if (SkillStr::IsNone(raw))
			{
				return {};
			}
			std::vector<std::string> parts{};
			SkillStr::Split(raw, ',', parts);
			std::vector<Mission> out{};
			out.reserve(parts.size());
			for (const std::string& p : parts)
			{
				Mission m = Mission::None;
				SkillStr::TryParseMission(p, m);
				out.push_back(m);
			}
			return out;
		}

		std::vector<Mission> GetMissionList(const std::string& key, const std::vector<Mission>& def = {}) const
		{
			return GetMissionList(key.c_str(), def);
		}

		template <typename Fn>
		void ForEachKey(Fn&& fn) const
		{
			if (!Valid())
			{
				return;
			}
			const char* secName = (_secPtr && _secPtr->Name && *_secPtr->Name) ? _secPtr->Name : _section.c_str();
			if (_ini && _secPtr)
			{
				const int count = _ini->GetKeyCount(secName);
				for (int i = 0; i < count; ++i)
				{
					const char* k = _ini->GetKeyName(secName, i);
					if (k && *k)
					{
						fn(k);
					}
				}
			}
			if (_overlay)
			{
				for (const auto& kv : _overlay->Entries)
				{
					if (_ini && _secPtr && _ini->Exists(secName, kv.first.c_str()))
					{
						continue;
					}
					fn(kv.first.c_str());
				}
			}
		}

	private:
		CCINIClass* _ini = nullptr;
		std::string _section{};
		INIClass::INISection* _secPtr = nullptr;
		const OverlaySection* _overlay = nullptr;
	};

	template <typename Fn>
	inline void ForEachSection(CCINIClass* pINI, Fn&& fn)
	{
		std::unordered_set<std::string> seen{};
		if (pINI)
		{
			InvalidateSectionCache(pINI);
			for (auto* sec = pINI->Sections.First(); sec && sec->IsValid(); sec = sec->Next())
			{
				if (sec->Name && *sec->Name)
				{
					const std::string key = SkillStr::Upper(SkillStr::TrimCopy(sec->Name));
					if (!key.empty() && seen.insert(key).second)
					{
						fn(sec->Name);
					}
				}
			}
			InvalidateSectionCache(pINI);
		}
		if (pINI == CCINIClass::INI_Rules)
		{
			auto& map = detail::OverlaySections();
			for (const std::string& secKey : detail::OverlaySectionOrder())
			{
				if (!seen.insert(secKey).second)
				{
					continue;
				}
				auto it = map.find(secKey);
				if (it != map.end())
				{
					fn(it->second.Name.c_str());
				}
			}
		}
	}

	inline std::string ResolveCustomArmorName(int armorIndex)
	{
		if (armorIndex < 11)
		{
			return {};
		}
		CCINIClass* rules = Rules();
		if (!rules)
		{
			return {};
		}
		const int customIdx = armorIndex - 11;
		if (customIdx < 0 || customIdx >= rules->GetKeyCount("ArmorTypes"))
		{
			return {};
		}
		const char* name = rules->GetKeyName("ArmorTypes", customIdx);
		return (name && *name) ? SkillStr::Lower(SkillStr::TrimCopy(name)) : std::string{};
	}
}
