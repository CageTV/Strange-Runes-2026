#pragma once

#include <filesystem>
#include <format>
#include <fstream>
#include <string>

// Debug switches from Data/SKSE/Plugins/StrangeRunesNG.ini, re-read on every new game and load
namespace Debug
{
	inline bool log = false;     // bLog: write every decision to StrangeRunesNG.log
	inline bool notify = false;  // bNotify: also show applied / skipped runes on screen

	inline void Load()
	{
		log = notify = false;
		std::ifstream file("Data/SKSE/Plugins/StrangeRunesNG.ini");
		for (std::string line; std::getline(file, line);) {
			std::erase_if(line, [](unsigned char c) { return std::isspace(c); });
			if (line == "bLog=1") {
				log = true;
			} else if (line == "bNotify=1") {
				notify = true;
			}
		}
		SKSE::log::info("debug: bLog={} bNotify={}", log, notify);
	}

	inline std::string Who(RE::Actor* a_actor)
	{
		const char* name = a_actor->GetDisplayFullName();
		return std::format("{} [{:08X}]", name ? name : "?", a_actor->GetFormID());
	}

	inline void Line(RE::Actor* a_actor, const std::string& a_text)
	{
		if (log) {
			SKSE::log::info("{}: {}", Who(a_actor), a_text);
		}
	}

	// Outcomes worth seeing on screen as well as in the log
	inline void Result(RE::Actor* a_actor, const std::string& a_text)
	{
		Line(a_actor, a_text);
		if (notify) {
			const char* name = a_actor->GetDisplayFullName();
			const auto text = std::format("Rune {}: {}", name ? name : "?", a_text);
#ifdef SR_LEGACY_COMMONLIB
			RE::DebugNotification(text.c_str(), nullptr, false);
#else
			RE::SendHUDMessage::ShowHUDMessage(text.c_str(), nullptr, false);
#endif
		}
	}
}
