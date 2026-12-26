#pragma once

// NPC runes, ported from PO3_RUNEDetectNPCCasting (Strange Runes by powerofthree).
// Everything here runs on the main thread.
namespace Runes
{
	enum class Event
	{
		kWeaponDraw,
		kBeginCastLeft,
		kBeginCastRight,
		kSpellFireLeft,
		kSpellFireRight,
		kCastStop,
		kWeaponSheathe
	};

	RE::TESForm* Find(std::string_view a_name);        // a form from the tables, or nullptr
	const char*  EffectState(RE::Actor* a_actor, RE::SpellItem* a_rune);
	bool LoadForms();                                  // false if StrangeRunes.esp is not loaded
	void OnAnimEvent(RE::Actor* a_actor, Event a_event);
	void OnEquip(RE::Actor* a_actor, RE::TESForm* a_object, bool a_equipped);
	void RemoveAll(RE::Actor* a_actor, const char* a_why);  // also clears leftovers stored in a save
	void Forget();                                     // new game / load: drop remembered state
}
