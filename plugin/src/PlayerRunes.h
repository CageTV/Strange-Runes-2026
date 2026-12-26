#pragma once

#include "Runes.h"

// Player runes, ported from PO3_RUNEDetectPlayerCasting (Strange Runes by powerofthree).
// Everything here runs on the main thread.
namespace PlayerRunes
{
	bool Load();  // needs Runes::LoadForms first
	void OnAnimEvent(Runes::Event a_event);
	void OnEquip(RE::TESForm* a_object, bool a_equipped);
	void Forget();    // new game / load: drop remembered state and pending work
	void AfterLoad();  // clear runes stored in the save, then recast permanent runes
}
